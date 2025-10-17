#include "Camera.hpp"



void trackbarExposure(int pos, void* userData) {
    if (pos == 0) pos = 1; // 曝光时间不能为 0
    Camera* camera = static_cast<Camera*>(userData);//为了与c接口同步，先用void* 再转
    
    // 1 单位 = 100 微秒 (us)
    const float US_PER_UNIT = 100.0f; 
    float exposureTime = (float)pos * US_PER_UNIT; 
    
    // **使用 unsigned int 重载来设置枚举值关闭自动曝光**
    // 这样会调用 MV_CC_SetEnumValue，符合 SDK 文档要求。
    camera->setParameter("ExposureAuto", (unsigned int)MV_EXPOSURE_AUTO_MODE_OFF); 
    camera->setParameter("ExposureTime", exposureTime); 
}

void trackbarGain(int pos, void* userData) {
    Camera* camera = static_cast<Camera*>(userData);
    
    // 1 单位 = 0.1 dB
    const float DB_PER_UNIT = 10.0f; 
    float gainValue = (float)pos / DB_PER_UNIT; 
    
    // **使用 unsigned int 重载来设置枚举值关闭自动增益**
    // 这样会调用 MV_CC_SetEnumValue，符合 SDK 文档要求。
    camera->setParameter("GainAuto", (unsigned int)MV_GAIN_MODE_OFF); 
    camera->setParameter("Gain", gainValue); 
}


Camera::Camera() {}

Camera::~Camera()
{
    stopGrabbing();
    close();
}

std::vector<MV_CC_DEVICE_INFO> Camera::enumDevices(unsigned int nTLayerType)
{
    std::vector<MV_CC_DEVICE_INFO> devices;
    MV_CC_DEVICE_INFO_LIST stDeviceList;
    int nRet = MV_CC_EnumDevices(nTLayerType, &stDeviceList);
    
    if (nRet == MV_OK) {
        for (unsigned int i = 0; i < stDeviceList.nDeviceNum; i++) {
            devices.push_back(*stDeviceList.pDeviceInfo[i]);
        }
    } else {
        std::cerr << "ERROR: MV_CC_EnumDevices failed! Status: 0x" 
                  << std::hex << nRet << std::dec << std::endl;
    }
    return devices;
}

bool Camera::init(unsigned int index, unsigned int nTLayerType)
{
    auto devices = enumDevices(nTLayerType);
    if (index >= devices.size()) {
        std::cerr << "ERROR: Device index " << index << " out of range." << std::endl;
        return false;
    }
    return init(devices[index]);
}

bool Camera::init(const MV_CC_DEVICE_INFO& deviceInfo)
{
    if (m_hDeviceHandle) {
        std::cout << "Camera already initialized, closing first." << std::endl;
        close();
    }
    
    m_stDevInfo = deviceInfo;
    
    int nRet = MV_CC_CreateHandle(&m_hDeviceHandle, &m_stDevInfo);
    CHECK_MV_STATUS(nRet, "MV_CC_CreateHandle");

    if (m_stDevInfo.nTLayerType == MV_GIGE_DEVICE) {
        unsigned int nValue = 3000; 
        nRet = MV_CC_SetIntValueEx(m_hDeviceHandle, "GevHeartbeatTimeout", nValue);
        if (nRet != MV_OK) {
             std::cerr << "WARNING: Set GevHeartbeatTimeout failed! Status: 0x" 
                       << std::hex << nRet << std::dec << std::endl;
        }
    }
    
    m_bConnected = true;
    return true;
}

bool Camera::open()
{
    if (!m_hDeviceHandle) return false;
    
    int nRet = MV_CC_OpenDevice(m_hDeviceHandle);
    CHECK_MV_STATUS(nRet, "MV_CC_OpenDevice");
    
    return true;
}

bool Camera::close()
{
    if (!m_hDeviceHandle) return true;
    
    int nRet = MV_CC_CloseDevice(m_hDeviceHandle);
    
    nRet = MV_CC_DestroyHandle(m_hDeviceHandle);

    m_hDeviceHandle = nullptr;
    m_bConnected = false;
    m_bGrabbing = false;
    
    return true;
}

bool Camera::startGrabbing()
{
    if (!m_hDeviceHandle || m_bGrabbing) return false;
    
    int nRet = MV_CC_RegisterImageCallBackEx(m_hDeviceHandle, imageCallback, this);
    CHECK_MV_STATUS(nRet, "MV_CC_RegisterImageCallBackEx");

    nRet = MV_CC_StartGrabbing(m_hDeviceHandle);
    CHECK_MV_STATUS(nRet, "MV_CC_StartGrabbing");
    
    m_bGrabbing = true;
    return true;
}

bool Camera::stopGrabbing()
{
    if (!m_hDeviceHandle || !m_bGrabbing) return true;
    
    int nRet = MV_CC_StopGrabbing(m_hDeviceHandle);
    m_bGrabbing = false;
    return true;
}

// (实例成员函数)
//允许用户（即使用 Camera 类的程序员）为特定的 Camera 实例设置一个额外的、自定义的图像处理函数
//m_imageCallback 的存在，让 Camera 类能够专注于 “如何采集图像”，而把 “拿到图像后做什么” 的权利和灵活性完全交给使用它的程序员
void Camera::setImageCallback(ImageCallback callback)
{
    m_imageCallback = callback;
}

int Camera::getParameter(const std::string& strNodeName, int& IntValueEx)
{
    if (!m_hDeviceHandle) return -1; // 句柄无效
    MVCC_INTVALUE_EX getIntValueEx{};
    int nRet = MV_CC_GetIntValueEx(m_hDeviceHandle, strNodeName.c_str(), &getIntValueEx);
    if (nRet != MV_OK)
    {
        std::cerr << "Get integer " << strNodeName << " value error! nRet=0x" << std::hex << nRet << std::dec << std::endl;
        return nRet;
    }
    IntValueEx = getIntValueEx.nCurValue;
    return nRet;
}

int Camera::getParameter(const std::string& strNodeName, float& FloatValue)
{
    if (!m_hDeviceHandle) return -1;
    MVCC_FLOATVALUE getFloatValue{};
    int nRet = MV_CC_GetFloatValue(m_hDeviceHandle, strNodeName.c_str(), &getFloatValue);
    if (nRet != MV_OK)
    {
        std::cerr << "Get float " << strNodeName << " value error! nRet=0x" << std::hex << nRet << std::dec << std::endl;
        return nRet;
    }
    FloatValue = getFloatValue.fCurValue;
    return nRet;
}

int Camera::getParameter(const std::string& strNodeName, bool& getBoolValue)
{
    if (!m_hDeviceHandle) return -1;
    int nRet = MV_CC_GetBoolValue(m_hDeviceHandle, strNodeName.c_str(), &getBoolValue);
    if (nRet != MV_OK)
    {
        std::cerr << "Get bool " << strNodeName << " value error! nRet=0x" << std::hex << nRet << std::dec << std::endl;
        return nRet;
    }
    return nRet;
}

int Camera::getParameter(const std::string& strNodeName, std::string& StringValue)
{
    if (!m_hDeviceHandle) return -1;
    MVCC_STRINGVALUE getStringValue{};
    int nRet = MV_CC_GetStringValue(m_hDeviceHandle, strNodeName.c_str(), &getStringValue);
    if (nRet != MV_OK)
    {
        std::cerr << "Get string " << strNodeName << " value error! nRet=0x" << std::hex << nRet << std::dec << std::endl;
        return nRet;
    }
    StringValue = std::string(getStringValue.chCurValue);
    return nRet;
}

int Camera::getParameter(const std::string& strNodeName, unsigned int& EnumValue)
{
    if (!m_hDeviceHandle) return -1;
    MVCC_ENUMVALUE getEnumValue{};
    int nRet = MV_CC_GetEnumValue(m_hDeviceHandle, strNodeName.c_str(), &getEnumValue);
    if (nRet != MV_OK)
    {
        std::cerr << "Get enum " << strNodeName << " value error! nRet=0x" << std::hex << nRet << std::dec << std::endl;
        return nRet;
    }
    EnumValue = getEnumValue.nCurValue;
    return nRet;
}

int Camera::setParameter(const std::string& strNodeName, int IntValue)
{
    if (!m_hDeviceHandle) return -1;
    int nRet = MV_CC_SetIntValueEx(m_hDeviceHandle, strNodeName.c_str(), IntValue);
    if (nRet != MV_OK)
    {
        std::cerr << "Set integer " << strNodeName << " value error! nRet=0x" << std::hex << nRet << std::dec << std::endl;
        return nRet;
    }
    return nRet;
}

int Camera::setParameter(const std::string& strNodeName, float FloatValue)
{
    if (!m_hDeviceHandle) return -1;
    int nRet = MV_CC_SetFloatValue(m_hDeviceHandle, strNodeName.c_str(), FloatValue);
    if (nRet != MV_OK)
    {
        std::cerr << "Set float " << strNodeName << " value error! nRet=0x" << std::hex << nRet << std::dec << std::endl;
        return nRet;
    }
    return nRet;
}

int Camera::setParameter(const std::string& strNodeName, bool bValue)
{
    if (!m_hDeviceHandle) return -1;
    int nRet = MV_CC_SetBoolValue(m_hDeviceHandle, strNodeName.c_str(), bValue);
    if (nRet != MV_OK)
    {
        std::cerr << "Set bool " << strNodeName << " value error! nRet=0x" << std::hex << nRet << std::dec << std::endl;
        return nRet;
    }
    return nRet;
}

int Camera::setParameter(const std::string& strNodeName, const std::string& stringValue)
{
    if (!m_hDeviceHandle) return -1;
    int nRet = MV_CC_SetStringValue(m_hDeviceHandle, strNodeName.c_str(), stringValue.c_str());
    if (nRet != MV_OK)
    {
        std::cerr << "Set string " << strNodeName << " value error! nRet=0x" << std::hex << nRet << std::dec << std::endl;
        return nRet;
    }
    return nRet;
}

int Camera::setParameter(const std::string& strNodeName, unsigned int EnumValue)
{
    if (!m_hDeviceHandle) return -1;
    int nRet = MV_CC_SetEnumValue(m_hDeviceHandle, strNodeName.c_str(), EnumValue);
    if (nRet != MV_OK)
    {
        std::cerr << "Set Enum " << strNodeName << " value error! nRet=0x" << std::hex << nRet << std::dec << std::endl;
        return nRet;
    }
    return nRet;
}

int Camera::setParameter(const std::string& strNodeName)
{
    if (!m_hDeviceHandle) return -1;
    int nRet = MV_CC_SetCommandValue(m_hDeviceHandle, strNodeName.c_str());
    if (nRet != MV_OK)
    {
        std::cerr << "Set Command " << strNodeName << " value error! nRet=0x" << std::hex << nRet << std::dec << std::endl;
        return nRet;
    }
    return nRet;
}

void __stdcall Camera::imageCallback(unsigned char* pData, MV_FRAME_OUT_INFO_EX* pFrameInfo, void* pUser)
{
    Camera* pThis = (Camera*)pUser;//原本静态函数无法访问实例，但是用这个传入地址，函数可以通过 pThis-> 访问到它需要操作的那个特定的 Camera 实例了
    if (pThis && pData && pFrameInfo) {
        pThis->processImage(pData, pFrameInfo);
        
        if (pThis->m_imageCallback) {
            pThis->m_imageCallback(pData, pFrameInfo);
        }
    }
}

//将相机 SDK 推送的原始字节流(pData) 转换成 OpenCV 可以识别的图像格式 (cv::Mat)，并以线程安全的方式存储起来供主程序使用
void Camera::processImage(unsigned char* pData, MV_FRAME_OUT_INFO_EX* pFrameInfo)
{
    if (!pData || !pFrameInfo) return;

    cv::Mat srcImage;
    int cvtCode = -1;

    if (pFrameInfo->enPixelType == PixelType_Gvsp_Mono8) 
    {
        srcImage = cv::Mat(pFrameInfo->nHeight, pFrameInfo->nWidth, CV_8UC1, pData);
    } 
    else if (pFrameInfo->enPixelType == PixelType_Gvsp_BayerRG8 ||
             pFrameInfo->enPixelType == PixelType_Gvsp_BayerGB8 ||
             pFrameInfo->enPixelType == PixelType_Gvsp_BayerBG8 ||
             pFrameInfo->enPixelType == PixelType_Gvsp_BayerGR8) 
    {
        srcImage = cv::Mat(pFrameInfo->nHeight, pFrameInfo->nWidth, CV_8UC1, pData);
        
        if (pFrameInfo->enPixelType == PixelType_Gvsp_BayerRG8) cvtCode = cv::COLOR_BayerRG2RGB;
        else if (pFrameInfo->enPixelType == PixelType_Gvsp_BayerGB8) cvtCode = cv::COLOR_BayerGB2RGB;
        else if (pFrameInfo->enPixelType == PixelType_Gvsp_BayerBG8) cvtCode = cv::COLOR_BayerBG2RGB;
        else if (pFrameInfo->enPixelType == PixelType_Gvsp_BayerGR8) cvtCode = cv::COLOR_BayerGR2RGB;
    }
    else if (pFrameInfo->enPixelType == PixelType_Gvsp_RGB8_Packed) 
    {
        srcImage = cv::Mat(pFrameInfo->nHeight, pFrameInfo->nWidth, CV_8UC3, pData);
        cvtCode = cv::COLOR_RGB2BGR; 
    }
    else if (pFrameInfo->enPixelType == PixelType_Gvsp_BGR8_Packed) 
    {
        srcImage = cv::Mat(pFrameInfo->nHeight, pFrameInfo->nWidth, CV_8UC3, pData);
    }
    else {
        std::cerr << "WARNING: Unsupported pixel format 0x" << std::hex << pFrameInfo->enPixelType << std::dec << std::endl;
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_frameMutex);//防止这边cvt主线程又读取
        if (cvtCode != -1) {
          
            cv::cvtColor(srcImage, m_globalFrame, cvtCode);
        } else {
            m_globalFrame = srcImage.clone(); 
        }
    }
}

