#include "PnPSolver.hpp"
#include <opencv2/calib3d.hpp>

// 小装甲板：灯条中心距约 135mm，灯条高度约 55mm
// 大装甲板：灯条中心距约 225mm，灯条高度约 55mm
const double SMALL_ARMOR_WIDTH  = 135.0;   
const double SMALL_ARMOR_HEIGHT = 55.0;
const double LARGE_ARMOR_WIDTH  = 225.0;
const double LARGE_ARMOR_HEIGHT = 55.0;

// 构建 3D 模型点（坐标系原点位于装甲板中心，单位：米）
// 3D点的顺序：左下、左上、右上、右下
static std::vector<cv::Point3f> buildArmorPoints(double w,double h){
    // 将毫米转换为米 ( / 1000.0 )，并取半宽/半高
    float half_w = float(w / 2.0 / 1000.0);
    float half_h = float(h / 2.0 / 1000.0);   
    return {
        {-half_w, -half_h,0},   // 左上  (X,Y,Z)
        {-half_w, half_h,0},   // 左下
        { half_w, half_h,0},   // 右下
        { half_w, -half_h,0}    // 右上



    };
}

PnPSolver::PnPSolver(const std::array<double,9>& K,
                     const std::vector<double>& D ):
                     _camera_matrix(cv::Mat(3, 3, CV_64F, const_cast<double*>(K.data())).clone()),
                     _dist_coeffs(cv::Mat(1, 5, CV_64F, const_cast<double*>(D.data())).clone())
{
    _small_armor_points = buildArmorPoints(SMALL_ARMOR_WIDTH, SMALL_ARMOR_HEIGHT);
    _large_armor_points = buildArmorPoints(LARGE_ARMOR_WIDTH, LARGE_ARMOR_HEIGHT);
}

bool PnPSolver::solvePnP(const Armor& armor, cv::Mat& rvec, cv::Mat& tvec) const
{
    // 根据装甲板类型选择 3D 点
    const auto& object_points = (armor.type == ArmorType::SMALL)
                                ? _small_armor_points : _large_armor_points;

    // 2D 图像点，顺序与 3D 点顺序 (左上, 左下, 右下, 右上) 对应
    std::vector<cv::Point2f> image_points = {
        armor.left_light.top,  // (对应 YOLO keypoints[0])
        armor.left_light.bottom,     // (对应 YOLO keypoints[1])
        armor.right_light.bottom,    // (对应 YOLO keypoints[2])
        armor.right_light.top  // (对应 YOLO keypoints[3])
    };

    // PnP 解算：使用 SOLVEPNP_IPPE 针对平面四点问题进行快速解算
    bool success = cv::solvePnP(object_points, image_points, _camera_matrix, _dist_coeffs,
                                rvec, tvec, false, cv::SOLVEPNP_ITERATIVE);


                                //以下均为调试代码

    /*std::cout << "3D Points (Object Points):" << std::endl;
    for (const auto& pt : object_points) {
        std::cout << pt << std::endl;
    }

    std::cout << "2D Points (Image Points):" << std::endl;
    for (const auto& pt : image_points) {
        std::cout << pt << std::endl;
    }*/
    
    // 如果解算成功，检查解的有效性 (z 坐标必须为正，即深度必须是正的)
    /*if (success) {
        // tvec.at<double>(2) 是深度 (Z 轴坐标)
        if (tvec.at<double>(2) < 0) {
            // 如果深度为负，说明是错误的反射解
            return false; 
        }
    }*/

    return success;
}