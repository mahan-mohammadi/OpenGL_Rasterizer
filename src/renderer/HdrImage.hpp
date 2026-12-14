#pragma once
#include <string>
#include <vector>
struct HdrImage { int width=0,height=0; std::vector<float> rgb; };
HdrImage loadExrEnvironment(const std::string& path);
