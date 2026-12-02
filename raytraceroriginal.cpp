#include <iostream>
#include <cmath>
#include <vector>
#include <chrono>
#include <fstream>
#include <thread>

struct Vec3{
    double x, y, z;

    Vec3 operator+(const Vec3& v ) const { return Vec3{x+v.x, y+v.y, z+v.z}; }
    Vec3 operator-(const Vec3& v ) const { return Vec3{x-v.x, y-v.y, z-v.z}; }
    Vec3 operator*(const Vec3& v ) const { return Vec3{x*v.x, y*v.y, z*v.z}; }
    Vec3 operator*(double t) const { return Vec3{x*t, y*t, z*t}; }

    double dot(const Vec3& v) const { return x*v.x + y*v.y + z*v.z; }

    double length() const { return std::sqrt(x*x + y*y + z*z); }

    Vec3 normalize() const {
        double len = length();
        return Vec3{x/len, y/len, z/len};
    }
};

struct Ray{
    Vec3 origin;
    Vec3 dir;

    Vec3 at(double t) const { return origin + dir * t; }
};

struct Sphere{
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

bool intersect_sphere(const Ray& ray, const Sphere& sphere, double t_min, double t_max, HitRecord& rec){
    Vec3 oc = ray.origin - sphere.center;
    double a = ray.dir.dot(ray.dir);
    double b = 2*oc.dot(ray.dir);
    double c = oc.dot(oc) - sphere.radius * sphere.radius;

    double discriminant = b*b - 4*a*c;
    if (discriminant < 0)
        return false;

    double sqrt_disc = std::sqrt(discriminant);
    double root = (-b - sqrt_disc) / (2*a);

    if (root < t_min || root > t_max){
        root = (-b + sqrt_disc) / (2*a);
        if (root < t_min || root > t_max)
            return false;
    }

    rec.t = root;
    rec.point = ray.at(rec.t);
    rec.normal = (rec.point - sphere.center).normalize();
    rec.color = sphere.color;
    rec.reflectivity = sphere.reflectivity;

    return true;
}


bool intersect_ground(const Ray& ray, double t_min, double t_max, HitRecord& rec){
   if(std::abs(ray.dir.y) < 1e-6) return false;

    double t = -ray.origin.y / ray.dir.y;

    if(t < t_min || t > t_max) return false;

    rec.t = t;
    rec.point = ray.at(rec.t);
    rec.normal = Vec3{0, 1, 0};
    rec.reflectivity = 0.25;

    int check_x = static_cast<int>(std::floor(rec.point.x));
    int check_z = static_cast<int>(std::floor(rec.point.z));
    if ((check_x + check_z) % 2 == 0) {
        rec.color = {0.85, 0.85, 0.85}; 
    } else {
        rec.color = {0.2, 0.2, 0.25};  
    }

   return true;
}

bool intersect_scene(const Ray& ray, const std::vector<Sphere>& spheres, HitRecord& closest_rec){
    HitRecord temp_rec;
    bool hit_anything  = false;
    double closest_so_far = 1e9;

    if(intersect_ground(ray, 0.001, closest_so_far, temp_rec)){
        hit_anything = true;
        closest_so_far = temp_rec.t;
        closest_rec = temp_rec;
    }

    for(const auto& sphere : spheres){
        if(intersect_sphere(ray, sphere, 0.001, closest_so_far, temp_rec)){
            hit_anything = true;
            closest_so_far = temp_rec.t;
            closest_rec = temp_rec;
        }
    }
   return hit_anything;
}

Vec3 trace_ray(const Ray& ray,const std::vector<Sphere>& spheres, const Vec3& light_dir, int depth){
    
    HitRecord rec;

    if(!intersect_scene(ray, spheres, rec)){
        double t = 0.5 * (ray.dir.normalize().y + 1.0);
        return Vec3{1.0, 1.0, 1.0} * (1.0 - t) + Vec3{0.5, 0.7, 1.0} * t;
    }

    double ambient = 0.15;
    double diffuse = 0.0;

    Ray shadow_ray{rec.point + rec.normal * 0.001, light_dir};

    HitRecord shadow_rec;
    if(!intersect_scene(shadow_ray, spheres, shadow_rec)){
        diffuse = std::max(0.0, rec.normal.dot(light_dir));
    }

    Vec3 local_color = rec.color * (ambient + 0.85 * diffuse);

    if(depth < 3 && rec.reflectivity > 0.0){
        Vec3 reflected_dir = ray.dir - rec.normal * 2 * ray.dir.dot(rec.normal);
        Ray reflected_ray{rec.point + rec.normal * 0.001, reflected_dir};
        Vec3 reflected_color = trace_ray(reflected_ray, spheres, light_dir, depth + 1);
        local_color = local_color * (1 - rec.reflectivity) + reflected_color * rec.reflectivity;
    }

    return local_color;
}


Vec3 render_pixel(int x, int y, int width, int height, const std::vector<Sphere>& spheres, const Vec3& light_dir){
    
    Vec3 camera_pos{0, 1.5, 4};
    double aspect_ratio = static_cast<double>(width) / height;
    Vec3 final_color{0, 0, 0};

    for(int sy = 0; sy < 2; ++sy){
        for(int sx = 0; sx < 2; ++sx){
            double u = (x + (sx + 0.5) / 2) / width;
            double v = (y + (sy + 0.5) / 2) / height;

            double screen_x = (2.0 * u - 1.0) * aspect_ratio;
            double screen_y = 1.0 - 2.0 * v;

            Vec3 ray_dir = Vec3{screen_x, screen_y - 0.2, -1.5}.normalize();
            Ray cam_ray{camera_pos, ray_dir};

            final_color = final_color + trace_ray(cam_ray, spheres, light_dir, 0);
        }
    }

    return final_color * 0.25;
}

void save_ppm(const std::string& filename, const std::vector<Vec3>& image, int width, int height) {
    std::ofstream file(filename, std::ios::binary);
    file << "P6\n" << width << " " << height << "\n255\n";
    for (const auto& c : image) {
        file.put(static_cast<unsigned char>(std::min(1.0, c.x) * 255));
        file.put(static_cast<unsigned char>(std::min(1.0, c.y) * 255));
        file.put(static_cast<unsigned char>(std::min(1.0, c.z) * 255));
    }
}

// Single-threaded ray tracing function
void ray_trace_single_threaded(std::vector<Vec3>& image, int width, int height, const std::vector<Sphere>& spheres, const Vec3& light_dir) {
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            image[y * width + x] = render_pixel(x, y, width, height, spheres, light_dir);
        }
    }
}

//static cyclic pixel rendering function
void ray_trace_static_cyclic_pixels(std::vector<Vec3>& image, int width, int height, const std::vector<Sphere>& spheres, const Vec3& light_dir, int num_threads) {
    std::vector<std::thread> threads;
    const int total_pixels = width * height;

    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([&, t]() {
            for (int i = t; i < total_pixels; i += num_threads) {
                int x = i % width;
                int y = i / width;
                image[y * width + x] = render_pixel(x, y, width, height, spheres, light_dir);
            }
        });
    }
    
    for (auto& thread : threads) {
        thread.join();
    }
}

// static cyclic tiles rendering function
void ray_trace_static_cyclic_tiles(std::vector<Vec3>& image, int width, int height, const std::vector<Sphere>& spheres, const Vec3& light_dir, int num_threads, int tile_size) {
    std::vector<std::thread> threads;

    int tiles_x = (width + tile_size - 1) / tile_size;
    int tiles_y = (height + tile_size - 1) / tile_size;
    int total_tiles = tiles_x * tiles_y;

    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([&image, width, height, &spheres, &light_dir, num_threads, tile_size, tiles_x, total_tiles, t]() {
            for (int tile_idx = t; tile_idx < total_tiles; tile_idx += num_threads) {
                int ty = tile_idx / tiles_x;
                int tx = tile_idx % tiles_x;

                int start_x = tx * tile_size;
                int end_x = std::min(start_x + tile_size, width);
                int start_y = ty * tile_size;
                int end_y = std::min(start_y + tile_size, height);

                for (int y = start_y; y < end_y; ++y) {
                    for (int x = start_x; x < end_x; ++x) {
                        image[y * width + x] = render_pixel(x, y, width, height, spheres, light_dir);
                    }
                }
            }
        });
    }

    for (auto& th : threads) {
        th.join();
    }
}

// dynamic tile rendering function
void ray_trace_dynamic_tiles(std::vector<Vec3>& image, int width, int height, const std::vector<Sphere>& spheres, const Vec3& light_dir, int num_threads, int tile_size = 32) {
    std::vector<std::thread> threads;

    int tiles_x = (width + tile_size - 1) / tile_size;
    int tiles_y = (height + tile_size - 1) / tile_size;
    int total_tiles = tiles_x * tiles_y;

    
    std::atomic<int> next_tile{0};

    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([&image, width, height, &spheres, &light_dir, tile_size, tiles_x, total_tiles, &next_tile]() {
            while (true) {
                
                int tile_idx = next_tile.fetch_add(1, std::memory_order_relaxed);
                if (tile_idx >= total_tiles) {
                    break; 
                }

                int ty = tile_idx / tiles_x;
                int tx = tile_idx % tiles_x;

                int start_x = tx * tile_size;
                int end_x = std::min(start_x + tile_size, width);
                int start_y = ty * tile_size;
                int end_y = std::min(start_y + tile_size, height);

                for (int y = start_y; y < end_y; ++y) {
                    for (int x = start_x; x < end_x; ++x) {
                        image[y * width + x] = render_pixel(x, y, width, height, spheres, light_dir);
                    }
                }
            }
        });
    }

    for (auto& th : threads) {
        th.join();
    }
}





int main(){

    const int width = 3840;
    const int height = 2400;

        std::vector<Sphere> spheres = {
        {{0.0, 1.0, -2.0}, 1.0, {0.9, 0.2, 0.2}, 0.6},   // Mərkəzdə böyük qırmızı güzgü kürə
        {{-2.2, 0.8, -2.5}, 0.8, {0.2, 0.8, 0.3}, 0.5},  // Solda yaşıl kürə
        {{2.2, 0.8, -2.5}, 0.8, {0.2, 0.4, 0.9}, 0.7},   // Sağda göy güzgü kürə
        {{0.0, 0.4, -0.5}, 0.4, {0.95, 0.8, 0.2}, 0.4}   // Öndə kiçik qızılı kürə
    };

    Vec3 light_dir = Vec3{1.0, 2.0, 1.5}.normalize();
    std::vector<Vec3> image_seq(width * height);


     int num_threads = std::thread::hardware_concurrency();

    // Single-threaded rendering
    auto start = std::chrono::steady_clock::now();
    ray_trace_single_threaded(image_seq, width, height, spheres, light_dir);    
    auto end = std::chrono::steady_clock::now();

    std::cout << "Single-threaded (" << width << "x" << height << "): "
              << std::chrono::duration<double>(end - start).count() << " s\n";

    
    std::cout << "Number of threads: " << num_threads << "\n";
    
    //static cyclic pixel rendering
    start = std::chrono::steady_clock::now();
    ray_trace_static_cyclic_pixels(image_seq, width, height, spheres, light_dir, num_threads);
    end = std::chrono::steady_clock::now();

    std::cout << "Static cyclic pixel rendering (" << width << "x" << height << "): "
              << std::chrono::duration<double>(end - start).count() << " s\n";
    
    //static cyclic tiles rendering
    const int tile_size = 32; 
    std::cout << "Tile size: " << tile_size << "\n";
    start = std::chrono::steady_clock::now();
    ray_trace_static_cyclic_tiles(image_seq, width, height, spheres, light_dir, num_threads , tile_size);
    end = std::chrono::steady_clock::now();

    std::cout << "Static cyclic tiles rendering (" << width << "x" << height << "): "
              << std::chrono::duration<double>(end - start).count() << " s\n";
    
    //dynamic tile rendering
    start = std::chrono::steady_clock::now();
    ray_trace_dynamic_tiles(image_seq, width, height, spheres, light_dir, num_threads , tile_size);
    end = std::chrono::steady_clock::now();

    std::cout << "Dynamic tile rendering (" << width << "x" << height << "): "
              << std::chrono::duration<double>(end - start).count() << " s\n";


    
        save_ppm("scene_single.ppm", image_seq, width, height);
    std::cout << "Image is generated: scene_single.ppm\n";


    return 0;
}