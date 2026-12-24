#pragma once
#include <algorithm>
#include <vector>
struct MetricWindow {
    std::vector<float> values;size_t cursor{};
    void Add(float v){if(values.size()<4096)values.push_back(v);else {values[cursor]=v;cursor=(cursor+1)%4096;}}
    float Percentile(float p) const {if(values.empty())return 0;auto copy=values;std::sort(copy.begin(),copy.end());return copy[static_cast<size_t>((copy.size()-1)*p)];}
    float Mean()const {float sum=0;for(float v:values)sum+=v;return values.empty()?0:sum/static_cast<float>(values.size());}
};
