#include "frame_export.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

bool EndsWith(const std::string& text, const std::string& suffix) {
    return text.size() >= suffix.size() &&
           text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool WriteRgbPpm(const std::string& path, const FrameData& frame) {
    if (frame.rgb.empty() || frame.rgb_width <= 0 || frame.rgb_height <= 0) {
        return false;
    }

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }

    out << "P6\n" << frame.rgb_width << " " << frame.rgb_height << "\n255\n";
    out.write(reinterpret_cast<const char*>(frame.rgb.data()),
              static_cast<std::streamsize>(frame.rgb.size()));
    return out.good();
}

bool WriteInfraredPgm(const std::string& path, const FrameData& frame) {
    if (frame.ir.empty() || frame.ir_width <= 0 || frame.ir_height <= 0) {
        return false;
    }

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }

    out << "P5\n" << frame.ir_width << " " << frame.ir_height << "\n255\n";
    out.write(reinterpret_cast<const char*>(frame.ir.data()),
              static_cast<std::streamsize>(frame.ir.size()));
    return out.good();
}

bool WriteDepthPgm(const std::string& path, const FrameData& frame) {
    if (frame.depth.empty() || frame.depth_width <= 0 || frame.depth_height <= 0) {
        return false;
    }

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }

    out << "P5\n" << frame.depth_width << " " << frame.depth_height << "\n65535\n";
    std::vector<std::uint8_t> bytes;
    bytes.reserve(frame.depth.size() * 2);
    for (std::uint16_t depth_mm : frame.depth) {
        bytes.push_back(static_cast<std::uint8_t>((depth_mm >> 8) & 0xff));
        bytes.push_back(static_cast<std::uint8_t>(depth_mm & 0xff));
    }
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    return out.good();
}

bool WritePointCloudPly(const std::string& path, const FrameData& frame) {
    if (frame.depth.empty() || frame.depth_width <= 0 || frame.depth_height <= 0) {
        return false;
    }

    // Nominal Kinect v2 intrinsics are close enough for a simple preview export.
    // Kinect v1 exports still produce a valid relative cloud even though the
    // exact focal length differs; hardware-calibrated registration is future work.
    const double fx = frame.depth_width > 400 ? 365.456 : 285.63;
    const double fy = fx;
    const double cx = static_cast<double>(frame.depth_width - 1) * 0.5;
    const double cy = static_cast<double>(frame.depth_height - 1) * 0.5;

    std::ostringstream body;
    int valid_points = 0;

    for (int y = 0; y < frame.depth_height; ++y) {
        for (int x = 0; x < frame.depth_width; ++x) {
            const std::uint16_t depth_mm = frame.depth[y * frame.depth_width + x];
            if (depth_mm < 350 || depth_mm > 6000) {
                continue;
            }

            const double z = static_cast<double>(depth_mm) / 1000.0;
            const double world_x = (static_cast<double>(x) - cx) / fx * z;
            const double world_y = (static_cast<double>(y) - cy) / fy * z;

            std::uint8_t r = 0;
            std::uint8_t g = 0;
            std::uint8_t b = 0;
            if (!frame.rgb.empty() && frame.rgb_width > 0 && frame.rgb_height > 0) {
                const int color_x = std::clamp(x * frame.rgb_width / frame.depth_width, 0, frame.rgb_width - 1);
                const int color_y = std::clamp(y * frame.rgb_height / frame.depth_height, 0, frame.rgb_height - 1);
                const std::size_t idx = static_cast<std::size_t>(color_y * frame.rgb_width + color_x) * 3;
                if (idx + 2 < frame.rgb.size()) {
                    r = frame.rgb[idx + 0];
                    g = frame.rgb[idx + 1];
                    b = frame.rgb[idx + 2];
                }
            }

            body << world_x << " " << world_y << " " << z << " "
                 << static_cast<int>(r) << " " << static_cast<int>(g) << " "
                 << static_cast<int>(b) << "\n";
            ++valid_points;
        }
    }

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }

    out << "ply\nformat ascii 1.0\nelement vertex " << valid_points << "\n"
        << "property float x\nproperty float y\nproperty float z\n"
        << "property uchar red\nproperty uchar green\nproperty uchar blue\nend_header\n"
        << body.str();
    return out.good();
}

} // namespace

bool ExportFrameToPath(const std::string& path, const FrameData& frame) {
    if (EndsWith(path, ".ppm")) {
        return WriteRgbPpm(path, frame);
    }
    if (EndsWith(path, ".ply")) {
        return WritePointCloudPly(path, frame);
    }
    if (EndsWith(path, ".pgm")) {
        const bool looks_like_depth =
            path.find("depth") != std::string::npos || path.find("mm") != std::string::npos;
        return looks_like_depth ? WriteDepthPgm(path, frame) : WriteInfraredPgm(path, frame);
    }
    return false;
}
