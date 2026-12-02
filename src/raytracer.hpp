#pragma once
#include <vector>
#include <cmath>
#include <thread>
#include <atomic>
#include <algorithm>
#include <chrono>

struct Vec3 {
    double x, y, z;

    Vec3 operator+(const Vec3& v) const { return {x + v.x, y + v.y, z + v.z}; }
    Vec3 operator-(const Vec3& v) const { return {x - v.x, y - v.y, z - v.z}; }
    Vec3 operator*(const Vec3& v) const { return {x * v.x, y * v.y, z * v.z}; }
    Vec3 operator*(double t) const { return {x * t, y * t, z * t}; }

    double dot(const Vec3& v) const { return x * v.x + y * v.y + z * v.z; }
    double length() const { return std::sqrt(x * x + y * y + z * z); }
    Vec3 normalize() const {
        double len = length();
        return (len > 0.0) ? Vec3{x / len, y / len, z / len} : Vec3{0.0, 0.0, 0.0};
    }
};

struct Ray {
    Vec3 origin;
    Vec3 dir;
    Vec3 at(double t) const { return origin + dir * t; }
};

struct Sphere {
    Vec3 center;
    double radius;
    Vec3 color;
    double reflectivity;
};

struct HitRecord {
    double t;
    Vec3 point;
    Vec3 normal;
    Vec3 color;
    double reflectivity;
};

inline bool intersect_sphere(const Ray& ray, const Sphere& sphere, double t_min, double t_max, HitRecord& rec) {
    Vec3 oc = ray.origin - sphere.center;
    double a = ray.dir.dot(ray.dir);
    double b = 2.0 * oc.dot(ray.dir);
    double c = oc.dot(oc) - sphere.radius * sphere.radius;

    double discriminant = b * b - 4.0 * a * c;
    if (discriminant < 0.0) return false;

    double sqrt_disc = std::sqrt(discriminant);
    double root = (-b - sqrt_disc) / (2.0 * a);
    if (root < t_min || root > t_max) {
        root = (-b + sqrt_disc) / (2.0 * a);
        if (root < t_min || root > t_max) return false;
    }

    rec.t = root;
    rec.point = ray.at(rec.t);
    rec.normal = (rec.point - sphere.center).normalize();
    rec.color = sphere.color;
    rec.reflectivity = sphere.reflectivity;
    return true;
}

inline bool intersect_ground(const Ray& ray, double t_min, double t_max, HitRecord& rec) {
    if (std::abs(ray.dir.y) < 1e-6) return false;
    double t = -ray.origin.y / ray.dir.y;
    if (t < t_min || t > t_max) return false;

    rec.t = t;
    rec.point = ray.at(rec.t);
    rec.normal = {0.0, 1.0, 0.0};
    rec.reflectivity = 0.25;

    int check_x = static_cast<int>(std::floor(rec.point.x));
    int check_z = static_cast<int>(std::floor(rec.point.z));
    rec.color = ((check_x + check_z) % 2 == 0) ? Vec3{0.85, 0.85, 0.85} : Vec3{0.2, 0.2, 0.25};
    return true;
}

inline bool intersect_scene(const Ray& ray, const std::vector<Sphere>& spheres, HitRecord& closest_rec) {
    HitRecord temp_rec;
    bool hit_anything = false;
    double closest_so_far = 1e9;

    if (intersect_ground(ray, 0.001, closest_so_far, temp_rec)) {
        hit_anything = true;
        closest_so_far = temp_rec.t;
        closest_rec = temp_rec;
    }

    for (const auto& sphere : spheres) {
        if (intersect_sphere(ray, sphere, 0.001, closest_so_far, temp_rec)) {
            hit_anything = true;
            closest_so_far = temp_rec.t;
            closest_rec = temp_rec;
        }
    }
    return hit_anything;
}

inline Vec3 trace_ray(const Ray& ray, const std::vector<Sphere>& spheres, const Vec3& light_dir, int depth) {
    HitRecord rec;
    if (!intersect_scene(ray, spheres, rec)) {
        double t = 0.5 * (ray.dir.normalize().y + 1.0);
        return Vec3{1.0, 1.0, 1.0} * (1.0 - t) + Vec3{0.5, 0.7, 1.0} * t;
    }

    double ambient = 0.15;
    double diffuse = 0.0;
    Ray shadow_ray{rec.point + rec.normal * 0.001, light_dir};
    HitRecord shadow_rec;
    if (!intersect_scene(shadow_ray, spheres, shadow_rec)) {
        diffuse = std::max(0.0, rec.normal.dot(light_dir));
    }

    Vec3 local_color = rec.color * (ambient + 0.85 * diffuse);

    if (depth < 3 && rec.reflectivity > 0.0) {
        Vec3 reflected_dir = ray.dir - rec.normal * (2.0 * ray.dir.dot(rec.normal));
        Ray reflected_ray{rec.point + rec.normal * 0.001, reflected_dir};
        Vec3 reflected_color = trace_ray(reflected_ray, spheres, light_dir, depth + 1);
        local_color = local_color * (1.0 - rec.reflectivity) + reflected_color * rec.reflectivity;
    }
    return local_color;
}

inline Vec3 render_pixel(int x, int y, int width, int height, const std::vector<Sphere>& spheres, const Vec3& light_dir) {
    Vec3 camera_pos{0.0, 1.5, 4.0};
    double aspect_ratio = static_cast<double>(width) / height;
    Vec3 final_color{0.0, 0.0, 0.0};

    for (int sy = 0; sy < 2; ++sy) {
        for (int sx = 0; sx < 2; ++sx) {
            double u = (x + (sx + 0.5) * 0.5) / width;
            double v = (y + (sy + 0.5) * 0.5) / height;

            double screen_x = (2.0 * u - 1.0) * aspect_ratio;
            double screen_y = 1.0 - 2.0 * v;

            Vec3 ray_dir = Vec3{screen_x, screen_y - 0.2, -1.5}.normalize();
            Ray cam_ray{camera_pos, ray_dir};
            final_color = final_color + trace_ray(cam_ray, spheres, light_dir, 0);
        }
    }
    return final_color * 0.25;
}

inline void ray_trace_single_threaded(std::vector<Vec3>& image, int width, int height, const std::vector<Sphere>& spheres, const Vec3& light_dir) {
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            image[y * width + x] = render_pixel(x, y, width, height, spheres, light_dir);
        }
    }
}

inline void ray_trace_static_cyclic_pixels(std::vector<Vec3>& image, int width, int height, const std::vector<Sphere>& spheres, const Vec3& light_dir, int num_threads, std::vector<int>* owner_map = nullptr, std::vector<double>* thread_times = nullptr) {
    std::vector<std::thread> threads;
    const int total_pixels = width * height;

    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([&, t]() {
            auto t_start = std::chrono::steady_clock::now();
            for (int i = t; i < total_pixels; i += num_threads) {
                int x = i % width;
                int y = i / width;
                image[i] = render_pixel(x, y, width, height, spheres, light_dir);
                if (owner_map) (*owner_map)[i] = t;
            }
            auto t_end = std::chrono::steady_clock::now();
            if (thread_times) {
                (*thread_times)[t] = std::chrono::duration<double, std::milli>(t_end - t_start).count();
            }
        });
    }
    for (auto& th : threads) th.join();
}

inline void ray_trace_static_cyclic_tiles(std::vector<Vec3>& image, int width, int height, const std::vector<Sphere>& spheres, const Vec3& light_dir, int num_threads, int tile_size = 32, std::vector<int>* owner_map = nullptr, std::vector<double>* thread_times = nullptr) {
    std::vector<std::thread> threads;
    int tiles_x = (width + tile_size - 1) / tile_size;
    int tiles_y = (height + tile_size - 1) / tile_size;
    int total_tiles = tiles_x * tiles_y;

    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([&, t]() {
            auto t_start = std::chrono::steady_clock::now();
            for (int tile_idx = t; tile_idx < total_tiles; tile_idx += num_threads) {
                int ty = tile_idx / tiles_x;
                int tx = tile_idx % tiles_x;
                int start_x = tx * tile_size;
                int end_x = std::min(start_x + tile_size, width);
                int start_y = ty * tile_size;
                int end_y = std::min(start_y + tile_size, height);

                for (int y = start_y; y < end_y; ++y) {
                    for (int x = start_x; x < end_x; ++x) {
                        int idx = y * width + x;
                        image[idx] = render_pixel(x, y, width, height, spheres, light_dir);
                        if (owner_map) (*owner_map)[idx] = t;
                    }
                }
            }
            auto t_end = std::chrono::steady_clock::now();
            if (thread_times) {
                (*thread_times)[t] = std::chrono::duration<double, std::milli>(t_end - t_start).count();
            }
        });
    }
    for (auto& th : threads) th.join();
}

inline void ray_trace_dynamic_tiles(std::vector<Vec3>& image, int width, int height, const std::vector<Sphere>& spheres, const Vec3& light_dir, int num_threads, int tile_size = 32, std::vector<int>* owner_map = nullptr, std::vector<double>* thread_times = nullptr) {
    std::vector<std::thread> threads;
    int tiles_x = (width + tile_size - 1) / tile_size;
    int tiles_y = (height + tile_size - 1) / tile_size;
    int total_tiles = tiles_x * tiles_y;
    std::atomic<int> next_tile{0};

    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([&, t]() {
            auto t_start = std::chrono::steady_clock::now();
            while (true) {
                int tile_idx = next_tile.fetch_add(1, std::memory_order_relaxed);
                if (tile_idx >= total_tiles) break;

                int ty = tile_idx / tiles_x;
                int tx = tile_idx % tiles_x;
                int start_x = tx * tile_size;
                int end_x = std::min(start_x + tile_size, width);
                int start_y = ty * tile_size;
                int end_y = std::min(start_y + tile_size, height);

                for (int y = start_y; y < end_y; ++y) {
                    for (int x = start_x; x < end_x; ++x) {
                        int idx = y * width + x;
                        image[idx] = render_pixel(x, y, width, height, spheres, light_dir);
                        if (owner_map) (*owner_map)[idx] = t;
                    }
                }
            }
            auto t_end = std::chrono::steady_clock::now();
            if (thread_times) {
                (*thread_times)[t] = std::chrono::duration<double, std::milli>(t_end - t_start).count();
            }
        });
    }
    for (auto& th : threads) th.join();
}
