#pragma once
#include <vector>
#include <string>
#include <fstream>
#include <algorithm>
#include <cmath>

struct Vec3; // Forward declaration

// 1. Doğruluq yoxlaması (Verification) - Rəng fərqini 1e-5 dəqiqliklə yoxlayır
template <typename ColorVec>
inline bool verify_images(const std::vector<ColorVec>& ref, const std::vector<ColorVec>& test) {
    if (ref.size() != test.size()) return false;
    for (size_t i = 0; i < ref.size(); ++i) {
        if (std::abs(ref[i].x - test[i].x) > 1e-5 ||
            std::abs(ref[i].y - test[i].y) > 1e-5 ||
            std::abs(ref[i].z - test[i].z) > 1e-5) {
            return false;
        }
    }
    return true;
}

// 2. 4K Ray Traced səhnəni .ppm formatında yadda saxlayır
template <typename ColorVec>
inline void save_scene_ppm(const std::string& filename, const std::vector<ColorVec>& image, int width, int height) {
    std::ofstream file(filename, std::ios::binary);
    file << "P6\n" << width << " " << height << "\n255\n";
    for (const auto& c : image) {
        file.put(static_cast<unsigned char>(std::min(1.0, std::max(0.0, c.x)) * 255));
        file.put(static_cast<unsigned char>(std::min(1.0, std::max(0.0, c.y)) * 255));
        file.put(static_cast<unsigned char>(std::min(1.0, std::max(0.0, c.z)) * 255));
    }
}

// 3. Thread-Ownership xəritəsi (Hansı plitəni/pikseli hansı thread-in hesabladığını göstərir)
inline void save_thread_map_ppm(const std::string& filename, const std::vector<int>& owner_map, int width, int height) {
    std::ofstream file(filename, std::ios::binary);
    file << "P6\n" << width << " " << height << "\n255\n";

    const unsigned char palette[8][3] = {
        {230, 25, 75},   // Thread 0: Qırmızı
        {60, 180, 75},   // Thread 1: Yaşıl
        {255, 225, 25},  // Thread 2: Sarı
        {0, 130, 200},   // Thread 3: Göy
        {245, 130, 48},  // Thread 4: Narıncı
        {145, 30, 180},  // Thread 5: Bənövşəyi
        {70, 240, 240},  // Thread 6: Firuzəyi
        {240, 50, 230}   // Thread 7: Çəhrayı
    };

    for (int i = 0; i < width * height; ++i) {
        int tid = owner_map[i] % 8;
        file.put(palette[tid][0]);
        file.put(palette[tid][1]);
        file.put(palette[tid][2]);
    }
}
