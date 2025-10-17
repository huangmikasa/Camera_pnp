#pragma once
#include <opencv2/opencv.hpp>
#include<vector>
#include<array>


enum class ArmorType {SMALL = 0 ,LARGE = 1};

struct Light{
    cv::Point2f top;
    cv::Point2f bottom;
};

struct Armor{
    ArmorType type;
    Light left_light;
    Light right_light;
};

class PnPSolver{
public:
    PnPSolver(const std::array<double,9>& camera_matrix,
             const std::vector<double>& dist_coeffs );

    bool solvePnP(const Armor&armor, cv::Mat& rvec,cv::Mat& tvec) const;

    const cv::Mat& getCameraMatrix() const { return _camera_matrix; }
    const cv::Mat& getDistCoeffs() const { return _dist_coeffs; }

private:
        cv::Mat _camera_matrix;
        cv::Mat _dist_coeffs;
        std::vector<cv::Point3f> _small_armor_points;
        std::vector<cv::Point3f> _large_armor_points;
};