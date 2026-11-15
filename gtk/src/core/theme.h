#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace ec {

[[nodiscard]] bool is_dark_luminance(double red, double green, double blue);

namespace theme {

using Colors = std::map<std::string, std::string>;

struct Theme final {
    Colors colors;
    bool dark{false};
    std::string mono_font;
};

[[nodiscard]] std::vector<std::string> gtk_css_paths(const std::string& config_directory);
[[nodiscard]] Colors gtk_colors(const std::vector<std::string>& paths);
[[nodiscard]] std::string font_family(const std::string& description);
[[nodiscard]] std::optional<double> luminance(const std::string& color);
[[nodiscard]] bool is_dark(const Colors& colors, bool prefer_dark);
[[nodiscard]] std::string font_stylesheet(const Theme& theme);

} // namespace theme
} // namespace ec
