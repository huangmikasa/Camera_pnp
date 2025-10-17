#include "Camera.hpp"
#include "PnPSolver.hpp"
#include <opencv2/imgproc.hpp>
#include <opencv2/calib3d.hpp> // 用于 cv::Rodrigues 和 cv::drawFrameAxes
#include <iostream>
#include <thread>
#include <chrono>
#include <cmath> // 用于 std::atan2, std::sqrt

#include "yolo_vino.hpp"
using Clock = std::chrono::high_resolution_clock;
using us = std::chrono::microseconds;

// 定义常量：将弧度转换为角度
const double RAD2DEG = 180.0 / CV_PI;

int main()
{
    SDKManager::initialize();//初始化SDK，只初始化一次

    auto devices = Camera::enumDevices();//遍历一遍设备
    if (devices.empty()) {
        std::cerr << "No camera devices found!" << std::endl;
        return -1;
    }
    std::cout << "Found " << devices.size() << " camera devices" << std::endl;

    Camera camera;
    if (!camera.init(0) || !camera.open()) {
        std::cerr << "Camera init/open failed!" << std::endl;
        return -1;
    }

    if (camera.getDeviceInfo().nTLayerType == MV_GIGE_DEVICE)  //查找一下相机
        camera.setParameter("TriggerMode", "Off");

    camera.setParameter("Width", 1440);  //设置分辨率
    camera.setParameter("Height", 1080);

    if (camera.setParameter("PixelFormat", (unsigned int)PixelType_Gvsp_BayerRG8) != MV_OK) {
        camera.setParameter("PixelFormat", (unsigned int)PixelType_Gvsp_Mono8);
        std::cout << "Using Mono8 pixel format" << std::endl;
    } else {
        std::cout << "Using BayerRG8 pixel format" << std::endl;
    }

    if (!camera.startGrabbing()) { //开始取流
        std::cerr << "Failed to start grabbing!" << std::endl;
        return -1;
    }

    /* ---------- 主线程显示 + 控制 ---------- */
    const std::string win = "Camera Display";
    
    cv::namedWindow(win, cv::WINDOW_NORMAL); 
    
    cv::resizeWindow(win, 800, 600); 

    cv::createTrackbar("Exposure (x100us)", win, nullptr, 500, trackbarExposure, &camera);
    cv::createTrackbar("Gain (x0.1dB)",     win, nullptr, 200, trackbarGain,     &camera);
    
    /* 立即应用初始值，并关闭自动曝光/增益 */
    trackbarExposure(300, &camera);
    trackbarGain(60, &camera);

    /* ---------- 等待第一帧 ---------- */
    // 确保数据流启动，m_globalFrame非空
    while (true) {
        {
            std::lock_guard<std::mutex> lock(camera.m_frameMutex);
            if (!camera.m_globalFrame.empty()) {
                break;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    /* ---------- 初始化 VINO & PnP ---------- */
    std::array<double, 9> K = {
    
/*              第一版
        2.393944977627374e+03,-0.5176,724.0722,
        0.0,2.3922e+03,587.4434,
        0.0,0.0,1.0*/

        

        2.3946e+03,0.0,725.4875,
        0.0,2.3926e+03,587.9573,
        0.0,0.0,1.0


    };
    //std::vector<double> D = {-0.0484,0.2943,0.00009963,0.00004177,0.0};
    std::vector<double> D = {-0.0125,0.1168,0.0,0.0,0.0};
    PnPSolver pnp(K, D);
    
    //  auto logger = std::make_unique<YoloVino::YoloVinoLogger>();
    auto logger = std::make_unique<YoloVino::YoloVinoLogger>(
    "/home/mikasa/视觉项目/Camera_pnp/vino_task/src/YoloVino/config/yolov5fourpoint_vino_config.yaml");

    logger->set_info_level(YoloVino::LoggerInfoLevel::debug_info);
    
    // YoloVino::Yolov8poseVino vino(std::move(logger));
    YoloVino::Yolov5fourpointVino vino(std::move(logger));

    /* ---------- 主线程显示循环 (核心实时逻辑) ---------- */

    std::string imgname;
    int f = 1;

    while (!camera.getExitRequested()) {
        cv::Mat frame;
        // 线程安全地获取最新帧
        {
            std::lock_guard<std::mutex> lock(camera.m_frameMutex);
            if (!camera.m_globalFrame.empty()) frame = camera.m_globalFrame.clone();
        }
        
        if (!frame.empty()) {
            
            // === 实时推理与姿态解算 (RTSA) ===       
            // 1. 实时推理
            auto results = vino.safe_predict(frame, cv::Rect(0,0,frame.cols,frame.rows));
            
            if (!results.empty()) {
                const auto& best = results[0];
                
                                
                // 2. 绘制旋转四边形（用 4 个角点）
                std::vector<cv::Point> poly(4);
                for (size_t i = 0; i < 4; ++i)
                    poly[i] = cv::Point(static_cast<int>(best.keypoints[i].x),
                    static_cast<int>(best.keypoints[i].y));
                cv::polylines(frame, poly, true, cv::Scalar(0, 255, 0), 2);


                // 绘制关键点 (4个角点)
                for (size_t i = 0; i < best.keypoints.size(); ++i) {
                    cv::Point2f kp(best.keypoints[i].x, best.keypoints[i].y);
                    cv::Scalar color = (i < 2) ? cv::Scalar(255, 0, 0) : cv::Scalar(0, 0, 255); 
                    cv::circle(frame, kp, 4, color, -1);
                }

                
                // 3. PnP 姿态解算
                if(best.keypoints.size() == 4){
                    Armor armor;
                    armor.type = (best.class_id == 0) ?  ArmorType::LARGE:ArmorType::SMALL ;
                    
                    // 映射 YOLO 关键点到 PnP 要求的顺序: 左上[0], 左下[1], 右下[2], 右上[3]
                    armor.left_light.top = cv::Point2f(best.keypoints[0].x, best.keypoints[0].y);
                    armor.left_light.bottom    = cv::Point2f(best.keypoints[1].x, best.keypoints[1].y);
                    armor.right_light.bottom   = cv::Point2f(best.keypoints[2].x, best.keypoints[2].y);
                    armor.right_light.top= cv::Point2f(best.keypoints[3].x, best.keypoints[3].y);

                    cv::Mat rvec, tvec;
                    if (pnp.solvePnP(armor, rvec, tvec)) {
                        
                        // --- 4. 提取和显示距离与欧拉角 ---
                        
                        // 4.1. 距离计算: tvec的模长 (L2范数)，单位：米
                        double distance = cv::norm(tvec);
                        
                        cv::Mat R;
                        cv::Rodrigues(rvec, R); // 旋转向量 -> 旋转矩阵

                        /*double determinant = cv::determinant(R);
                        std::cout << "Determinant of Rotation Matrix: " << determinant << std::endl;*/
                        /*std::cout << "Rotation vector (rvec):" << std::endl;
                        std::cout << rvec.t() << std::endl;
                        std::cout << "Rotation matrix (R):" << std::endl;
                        std::cout << R << std::endl;*/


                        /*                  第一版
                        double yaw = std::atan2(-R.at<double>(2, 0), R.at<double>(2, 2)) * RAD2DEG;
                        double pitch = std::atan2(-R.at<double>(0, 1), R.at<double>(1, 1)) * RAD2DEG;
                        double roll = std::asin(R.at<double>(2, 1)) * RAD2DEG;*/
                    
                        double yaw   = std::atan2(R.at<double>(0, 2),R.at<double>(2, 2)) * RAD2DEG;
                        double pitch = std::asin(-R.at<double>(1, 2)) * RAD2DEG;
                        double roll  = std::atan2(R.at<double>(1, 0), R.at<double>(1, 1)) * RAD2DEG;


                        // 1. 定义世界系三轴+原点（单位：米）
                        std::vector<cv::Point3f> axis3D = {
                            {0, 0, 0},      // 原点
                            {0.08f, 0, 0},   // X向右  → 红色
                            {0, 0.08f, 0},   // Y向下  → 绿色
                            {0, 0, -0.08f}    // Z向外  → 蓝色
                        };

                        // 2. 投影到图像
                        std::vector<cv::Point2f> axis2D;
                        cv::projectPoints(axis3D, rvec, tvec, pnp.getCameraMatrix(), pnp.getDistCoeffs(), axis2D);

                        // 3. 画箭头 (颜色与轴对应)
                        cv::arrowedLine(frame, axis2D[0], axis2D[1], cv::Scalar(0, 0, 255), 3); // X轴 = 红色
                        cv::arrowedLine(frame, axis2D[0], axis2D[2], cv::Scalar(0, 255, 0), 3); // Y轴 = 绿色
                        cv::arrowedLine(frame, axis2D[0], axis2D[3], cv::Scalar(255, 0, 0), 3); // Z轴 = 蓝色

                        // 4.4. 图像上显示数据 (距离和欧拉角)
                        std::string dist_text = cv::format("Dist: %.2f m", distance);
                        std::string yaw_text = cv::format("Yaw: %.2f deg", yaw);
                        std::string pitch_text = cv::format("Pitch: %.2f deg", pitch);
                        std::string roll_text = cv::format("Roll: %.2f deg", roll);
                        
                        // 在图像左上方显示数据，颜色为白色
                        cv::putText(frame, dist_text, cv::Point(20, 50), 
                                    cv::FONT_HERSHEY_SIMPLEX, 1.0, cv::Scalar(255, 255, 255), 2);
                        cv::putText(frame, yaw_text, cv::Point(20, 90), 
                                    cv::FONT_HERSHEY_SIMPLEX, 1.0, cv::Scalar(255, 255, 255), 2);
                        cv::putText(frame, pitch_text, cv::Point(20, 130), 
                                    cv::FONT_HERSHEY_SIMPLEX, 1.0, cv::Scalar(255, 255, 255), 2);
                        cv::putText(frame, roll_text, cv::Point(20, 170), 
                                    cv::FONT_HERSHEY_SIMPLEX, 1.0, cv::Scalar(255, 255, 255), 2);            

                    }
                }
            }
            

            cv::imshow(win, frame);
        }else {
            // 当没有帧时，短暂休眠，避免 CPU 空转
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        
        int key = cv::waitKey(1);
        // Esc 键 (27)退出
        if (key == 27) { 
             camera.setExitRequested(true);
        }
        
        // 使用 'q' 或 'Q' 键进行截图保存
        if (key == 'q' || key == 'Q')
        {
            if (!frame.empty()){
                imgname = std::to_string(f++) + ".jpg";
                imwrite(imgname, frame);
                std::cout << "Saved image: " << imgname << std::endl;
            }
        }
    }
    cv::destroyAllWindows();

    /* ---------- 清理 ---------- */
    camera.stopGrabbing();
    camera.close();
    std::cout << "Camera stopped successfully!" << std::endl;
    return 0;
}