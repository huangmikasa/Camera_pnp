#pragma once

#include "MvCameraControl.h"
#include <opencv2/opencv.hpp>
#include <functional> 
#include <vector>
#include <thread>  
#include <mutex>   
#include <iostream>
#include <string> 

//检查是否报错，返回状况以便检查
#define CHECK_MV_STATUS(status, msg)                                           \
    do {                                                                       \
        if ((status) != MV_OK) {                                               \
            std::cerr << "ERROR: " << (msg) << " failed! Status: 0x"           \
                      << std::hex << (status) << std::dec << std::endl;        \
            return false;                                                      \
        }                                                                      \
    } while (0) //do { ... } while (0)是一个常见的 C/C++ 宏技巧 std::hex	将后续输出的整数（status）格式设置为 十六进制  std::dec	将后续输出的整数格式恢复为 十进制 


/* 前置声明，函数实体在 Camera.cpp */
void trackbarExposure(int pos, void *userdata);
void trackbarGain(int pos, void *userdata);

// 图像处理回调函数类型
using ImageCallback = std::function<void(unsigned char*, MV_FRAME_OUT_INFO_EX*)>;//使用fuction可以让我们输入的函数里面的参数可以储存带捕获的lambda表达式或者非静态成员变量（非静态成员变量必须初始化代表有this指针，但是fution可以省去这一步）

class Camera
{
public:
    Camera();
    ~Camera();

    // 静态函数：枚举所有设备，静态成员函数目的是执行与类本身相关，但与类的任何特定对象实例无关的操作
    //静态函数 → 不使用 this 指针，不能访问非静态成员变量。
    //非静态函数 → 使用 this 指针，可以访问所有成员变量。
    static std::vector<MV_CC_DEVICE_INFO> enumDevices(unsigned int nTLayerType = MV_GIGE_DEVICE | MV_USB_DEVICE);
    
    // 初始化相机：通过索引
    bool init(unsigned int index = 0, unsigned int nTLayerType = MV_GIGE_DEVICE | MV_USB_DEVICE);
    // 初始化相机：通过设备信息
    bool init(const MV_CC_DEVICE_INFO& deviceInfo);
    
    // 打开设备
    bool open();
    // 关闭设备
    bool close();
    
    // 开始采集
    bool startGrabbing();
    // 停止采集
    bool stopGrabbing();
    
    void setImageCallback(ImageCallback callback);
    
    // 获取参数
    int getParameter(const std::string& strNodeName, int& IntValueEx);
    int getParameter(const std::string& strNodeName, float& FloatValue);
    int getParameter(const std::string& strNodeName, bool& getBoolValue);
    int getParameter(const std::string& strNodeName, std::string& StringValue);
    int getParameter(const std::string& strNodeName, unsigned int& EnumValue);
    
    // 设置参数
    int setParameter(const std::string& strNodeName, int IntValue);
    int setParameter(const std::string& strNodeName, float FloatValue);
    int setParameter(const std::string& strNodeName, bool bValue);
    int setParameter(const std::string& strNodeName, const std::string& stringValue);
    int setParameter(const std::string& strNodeName, unsigned int EnumValue);
    int setParameter(const std::string& strNodeName); // Command 类型
    
    bool isConnected() const { return m_bConnected; }
    
    MV_CC_DEVICE_INFO getDeviceInfo() const { return m_stDevInfo; }
    
    
    // 图像处理函数（内部调用）
    void processImage(unsigned char* pData, MV_FRAME_OUT_INFO_EX* pFrameInfo);
    
    void setExitRequested(bool exit) { m_exitRequested = exit; }
    bool getExitRequested() const { return m_exitRequested; }

    void* getHandle() const { return m_hDeviceHandle; }

private:
    // MvCameraControl SDK 注册的回调函数 这个函数的存在是为了作为一个桥梁，专门接收 MvCameraControl SDK 推送过来的图像数据
    static void __stdcall imageCallback(unsigned char* pData, MV_FRAME_OUT_INFO_EX* pFrameInfo, void* pUser);
    //__stdcall 确保了回调函数与 MvCameraControl SDK 的底层接口规则完全匹配，是保证程序稳定运行的兼容性要求。
    void* m_hDeviceHandle = nullptr; // 初始化为 nullptr
    MV_CC_DEVICE_INFO m_stDevInfo = {}; // 初始化结构体
    bool m_bConnected = false;
    bool m_bGrabbing = false;
    ImageCallback m_imageCallback = nullptr;
public:   
    // 线程安全图像数据
    cv::Mat m_globalFrame;
    std::mutex m_frameMutex;
    bool m_exitRequested = false;
};

class SDKManager {
private:
    // 私有构造函数，防止外部实例化
    SDKManager() {
        int nRet = MV_CC_Initialize();
        if (nRet != MV_OK) {
            std::cerr << "WARNING: MV_CC_Initialize failed! Status: 0x" 
                      << std::hex << nRet << std::dec << std::endl;
        } else {
            std::cout << "MvCameraControl SDK initialized." << std::endl;
        }
    }
    
    // 私有析构函数，在程序结束时自动调用 MV_CC_Finalize
    ~SDKManager() {
        MV_CC_Finalize();
        std::cout << "MvCameraControl SDK finalized." << std::endl;
    }

public:
    // 获取单例实例，核心作用是确保 MvCameraControl SDK 的初始化 (MV_CC_Initialize()) 在整个程序运行期间只执行一次，并且只被执行一次，同时确保在程序结束时进行清理 (MV_CC_Finalize())
    static void initialize() {
        static SDKManager instance; // 局部静态对象，保证线程安全初始化 
    }
};