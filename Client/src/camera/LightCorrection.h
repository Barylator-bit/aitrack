#pragma once
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>

// Per-stream scratch. No camera property writes, no retained frame history.
class LightCorrection {
    cv::Mat sample, gray, lut, ycc, luma, contrast;
    cv::Ptr<cv::CLAHE> clahe;
    double level=-1;
    int lutKey=-1;
public:
    double brightness=0, gamma=1;
    void apply(cv::Mat& image,int mode) {
        const int x=image.cols/5, y=image.rows/6;
        cv::resize(image(cv::Rect(x,y,image.cols-2*x,image.rows-2*y)),
                   sample,cv::Size(48,36),0,0,cv::INTER_LINEAR);
        cv::cvtColor(sample,gray,cv::COLOR_BGR2GRAY);
        brightness=cv::mean(gray)[0];
        level=level<0 ? brightness : level + (brightness-level)*(brightness>level ? .35 : .18);
        gamma=1;
        if (!mode || level>=100) return;
        // Bring the central area towards 100/255, with a bound on noise gain.
        const double target=std::log(100./255.) / std::log((std::max)(1.,level)/255.);
        int key=(std::max)(mode==2 ? 36 : 45,cvRound(100*target));
        gamma=key*.01;
        if (key!=lutKey) {
            lut.create(1,256,CV_8U);
            for (int i=0;i<256;++i)
                lut.at<uchar>(0,i)=cv::saturate_cast<uchar>(255.*std::pow(i/255.,gamma));
            lutKey=key;
        }
        cv::LUT(image,lut,image);
        if (mode!=2) return;
        if (!clahe) clahe=cv::createCLAHE(2.,cv::Size(8,6));
        cv::cvtColor(image,ycc,cv::COLOR_BGR2YCrCb);
        cv::extractChannel(ycc,luma,0);
        clahe->apply(luma,contrast);
        double weight=(std::min)(.65,(100.-level)/50.);
        cv::addWeighted(luma,1-weight,contrast,weight,0,luma);
        cv::insertChannel(luma,ycc,0);
        cv::cvtColor(ycc,image,cv::COLOR_YCrCb2BGR);
    }
};
