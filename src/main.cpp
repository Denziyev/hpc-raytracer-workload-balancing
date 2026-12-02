#include <iostream>
#include <vector>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <algorithm>
#include "raytracer.hpp"
#include "exporter.hpp"

int main() {
    const int width = 3840;
    const int height = 2400;
    const int max_threads = std::thread::hardware_concurrency();

    std::vector<Sphere> spheres = {
        {{0.0, 1.0, -2.0}, 1.0, {0.9, 0.2, 0.2}, 0.6},
        {{-2.2, 0.8, -2.5}, 0.8, {0.2, 0.8, 0.3}, 0.5},
        {{2.2, 0.8, -2.5}, 0.8, {0.2, 0.4, 0.9}, 0.7},
        {{0.0, 0.4, -0.5}, 0.4, {0.95, 0.8, 0.2}, 0.4}
    };
    Vec3 light_dir = Vec3{1.0, 2.0, 1.5}.normalize();

    std::vector<Vec3> img_seq(width * height);
    std::vector<Vec3> img_par(width * height);

    std::cout << "=== 4K Ray Tracing HPC Benchmark (" << width << "x" << height << ", " << max_threads << " threads) ===\n\n";

    auto t0 = std::chrono::steady_clock::now();
    ray_trace_single_threaded(img_seq, width, height, spheres, light_dir);
    auto t1 = std::chrono::steady_clock::now();
    double time_seq = std::chrono::duration<double>(t1 - t0).count();
    std::cout << std::fixed << std::setprecision(4);
    std::cout << "[1] Single-Threaded:      " << time_seq << " s | Speedup: 1.00x\n";

    t0 = std::chrono::steady_clock::now();
    ray_trace_static_cyclic_pixels(img_par, width, height, spheres, light_dir, max_threads);
    t1 = std::chrono::steady_clock::now();
    double time_cp = std::chrono::duration<double>(t1 - t0).count();
    std::cout << "[2] Static Cyclic Pixels: " << time_cp << " s | Speedup: " << time_seq / time_cp
              << "x | Valid: " << (verify_images(img_seq, img_par) ? "PASSED" : "FAILED") << "\n";

    t0 = std::chrono::steady_clock::now();
    ray_trace_static_cyclic_tiles(img_par, width, height, spheres, light_dir, max_threads, 32);
    t1 = std::chrono::steady_clock::now();
    double time_ct = std::chrono::duration<double>(t1 - t0).count();
    std::cout << "[3] Static Cyclic Tiles:  " << time_ct << " s | Speedup: " << time_seq / time_ct
              << "x | Valid: " << (verify_images(img_seq, img_par) ? "PASSED" : "FAILED") << "\n";

    t0 = std::chrono::steady_clock::now();
    ray_trace_dynamic_tiles(img_par, width, height, spheres, light_dir, max_threads, 32);
    t1 = std::chrono::steady_clock::now();
    double time_dt = std::chrono::duration<double>(t1 - t0).count();
    std::cout << "[4] Dynamic Tiles:        " << time_dt << " s | Speedup: " << time_seq / time_dt
              << "x | Valid: " << (verify_images(img_seq, img_par) ? "PASSED" : "FAILED") << "\n\n";

    std::cout << "Generating 4K scene and Thread-Ownership maps...\n";
    save_scene_ppm("results/scene_4k.ppm", img_par, width, height);

    std::vector<int> owner_map(width * height);
    ray_trace_static_cyclic_tiles(img_par, width, height, spheres, light_dir, max_threads, 64, &owner_map);
    save_thread_map_ppm("results/map_static_tiles.ppm", owner_map, width, height);

    ray_trace_dynamic_tiles(img_par, width, height, spheres, light_dir, max_threads, 64, &owner_map);
    save_thread_map_ppm("results/map_dynamic_tiles.ppm", owner_map, width, height);

    std::ofstream csv("results/benchmark_results.csv");
    csv << "Experiment,Parameter,Method,Time_s,Speedup\n";

    for (int nt : {1, 2, 4, 8, 16, 24, 32}) {
        if (nt > max_threads) break;
        t0 = std::chrono::steady_clock::now();
        ray_trace_static_cyclic_pixels(img_par, width, height, spheres, light_dir, nt);
        double d_cp = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

        t0 = std::chrono::steady_clock::now();
        ray_trace_static_cyclic_tiles(img_par, width, height, spheres, light_dir, nt, 32);
        double d_ct = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

        t0 = std::chrono::steady_clock::now();
        ray_trace_dynamic_tiles(img_par, width, height, spheres, light_dir, nt, 32);
        double d_dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

        csv << "StrongScaling," << nt << ",StaticCyclicPixels," << d_cp << "," << time_seq / d_cp << "\n";
        csv << "StrongScaling," << nt << ",StaticCyclicTiles," << d_ct << "," << time_seq / d_ct << "\n";
        csv << "StrongScaling," << nt << ",DynamicTiles," << d_dt << "," << time_seq / d_dt << "\n";
    }

    for (int ts : {8, 16, 32, 64, 128}) {
        t0 = std::chrono::steady_clock::now();
        ray_trace_static_cyclic_tiles(img_par, width, height, spheres, light_dir, max_threads, ts);
        double d_ct = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

        t0 = std::chrono::steady_clock::now();
        ray_trace_dynamic_tiles(img_par, width, height, spheres, light_dir, max_threads, ts);
        double d_dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

        csv << "TileSweep," << ts << ",StaticCyclicTiles," << d_ct << "," << time_seq / d_ct << "\n";
        csv << "TileSweep," << ts << ",DynamicTiles," << d_dt << "," << time_seq / d_dt << "\n";
    }

    std::ofstream imb_csv("results/thread_imbalance.csv");
    imb_csv << "Method,ThreadID,Active_ms,Idle_ms\n";

    auto log_imbalance = [&](const std::string& name, const std::vector<double>& times) {
        double max_t = *std::max_element(times.begin(), times.end());
        for (int t = 0; t < max_threads; ++t) {
            imb_csv << name << "," << t << "," << times[t] << "," << (max_t - times[t]) << "\n";
        }
    };

    std::vector<double> t_times(max_threads);
    ray_trace_static_cyclic_pixels(img_par, width, height, spheres, light_dir, max_threads, nullptr, &t_times);
    log_imbalance("StaticCyclicPixels", t_times);

    ray_trace_static_cyclic_tiles(img_par, width, height, spheres, light_dir, max_threads, 128, nullptr, &t_times);
    log_imbalance("StaticCyclicTiles", t_times);

    ray_trace_dynamic_tiles(img_par, width, height, spheres, light_dir, max_threads, 128, nullptr, &t_times);
    log_imbalance("DynamicTiles", t_times);

    std::cout << "All benchmarks and thread imbalance logs saved to results/!\n";
    return 0;
}
