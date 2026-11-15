#include "core/theme.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <regex>
#include <set>
#include <sstream>

namespace ec {
namespace {

const std::regex comment_pattern(R"(/\*[\s\S]*?\*/)");
const std::regex import_pattern(
    R"re(@import\s+(?:url\(\s*)?["']?([^"')\s;]+)["']?\s*\)?\s*;)re");
const std::regex define_pattern(R"(@define-color\s+([\w-]+)\s+([^;]+);)");
const std::regex css_color_pattern(R"(#[0-9a-fA-F]{3,8}|rgba?\([^()]*\))");
const std::regex font_size_pattern(R"(\s+\d+(?:\.\d+)?(?:px)?$)");
const std::regex font_styles_pattern(
    R"((?:\s+(?:thin|ultra-light|extra-light|light|semi-light|book|regular|normal|medium|semi-bold|demi-bold|bold|ultra-bold|extra-bold|heavy|black|italic|oblique|condensed|expanded))+$)",
    std::regex::icase);
const std::regex hex_pattern(R"(#([0-9a-fA-F]{3}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8}))");
const std::regex number_pattern(R"([\d.]+)");

constexpr const char* fallback_mono = R"("Adwaita Mono", "JetBrains Mono", monospace)";
constexpr const char* mono_classes = ".mono, .wordmark, .section-label, .ec-chip";

std::optional<std::string> read_text(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::nullopt;
    }
    std::ostringstream text;
    text << file.rdbuf();
    return std::regex_replace(text.str(), comment_pattern, "");
}

std::string trimmed(const std::string& text) {
    constexpr const char* whitespace = " \t\r\n\f\v";
    const auto first = text.find_first_not_of(whitespace);
    return first == std::string::npos
               ? std::string{}
               : text.substr(first, text.find_last_not_of(whitespace) - first + 1U);
}

std::string quoted(const std::string& family) {
    std::string clean;
    for (const char character : family) {
        if (character != '\\' && character != '"') {
            clean += character;
        }
    }
    return '"' + clean + '"';
}

} // namespace

bool is_dark_luminance(const double red, const double green, const double blue) {
    const auto clamp = [](const double value) { return std::clamp(value, 0.0, 1.0); };
    const double value =
        (0.2126 * clamp(red)) + (0.7152 * clamp(green)) + (0.0722 * clamp(blue));
    return value < 0.5;
}

namespace theme {

std::vector<std::string> gtk_css_paths(const std::string& config_directory) {
    namespace fs = std::filesystem;
    std::vector<std::string> found;
    std::function<void(const fs::path&)> visit = [&](const fs::path& path) {
        std::error_code error;
        const std::string key = path.string();
        if (std::ranges::find(found, key) != found.end() || !fs::is_regular_file(path, error)) {
            return;
        }
        found.push_back(key);
        const auto text = read_text(key);
        if (!text) {
            return;
        }
        for (auto iterator = std::sregex_iterator(text->begin(), text->end(), import_pattern);
             iterator != std::sregex_iterator(); ++iterator) {
            std::string target = (*iterator)[1].str();
            const bool local =
                target.find("://") == std::string::npos || target.starts_with("file://");
            if (!local) {
                continue;
            }
            if (target.starts_with("file://")) {
                target.erase(0, 7);
            }
            fs::path resolved = fs::weakly_canonical(path.parent_path() / target, error);
            if (error) {
                resolved = (path.parent_path() / target).lexically_normal();
            }
            visit(resolved);
        }
    };
    visit(fs::path(config_directory) / "gtk-4.0" / "gtk.css");
    return found;
}

Colors gtk_colors(const std::vector<std::string>& paths) {
    Colors raw;
    for (const auto& path : paths) {
        const auto text = read_text(path);
        if (!text) {
            continue;
        }
        for (auto iterator = std::sregex_iterator(text->begin(), text->end(), define_pattern);
             iterator != std::sregex_iterator(); ++iterator) {
            raw[(*iterator)[1].str()] = trimmed((*iterator)[2].str());
        }
    }

    std::function<std::optional<std::string>(const std::string&, std::set<std::string>)> resolve =
        [&](const std::string& value,
            std::set<std::string> seen) -> std::optional<std::string> {
        if (!value.empty() && value.front() == '@') {
            const auto name = value.substr(1);
            const auto found = raw.find(name);
            if (seen.contains(name) || found == raw.end()) {
                return std::nullopt;
            }
            seen.insert(name);
            return resolve(found->second, std::move(seen));
        }
        return std::regex_match(value, css_color_pattern) ? std::optional<std::string>{value}
                                                          : std::nullopt;
    };

    Colors colors;
    for (const auto& [name, value] : raw) {
        if (const auto color = resolve(value, {})) {
            colors[name] = *color;
        }
    }
    return colors;
}

std::string font_family(const std::string& description) {
    std::string family = std::regex_replace(trimmed(description), font_size_pattern, "");
    family = trimmed(std::regex_replace(family, font_styles_pattern, ""));
    while (!family.empty() && family.back() == ',') {
        family.pop_back();
    }
    return family;
}

std::optional<double> luminance(const std::string& color) {
    double red = 0.0;
    double green = 0.0;
    double blue = 0.0;
    std::smatch match;
    if (std::regex_match(color, match, hex_pattern)) {
        std::string digits = match[1].str();
        if (digits.size() == 3U) {
            digits = {digits[0], digits[0], digits[1], digits[1], digits[2], digits[2]};
        }
        red = std::stoi(digits.substr(0, 2), nullptr, 16);
        green = std::stoi(digits.substr(2, 2), nullptr, 16);
        blue = std::stoi(digits.substr(4, 2), nullptr, 16);
    } else {
        std::vector<double> numbers;
        for (auto iterator = std::sregex_iterator(color.begin(), color.end(), number_pattern);
             iterator != std::sregex_iterator() && numbers.size() < 3U; ++iterator) {
            try {
                numbers.push_back(std::stod(iterator->str()));
            } catch (const std::exception&) {
                return std::nullopt;
            }
        }
        if (numbers.size() < 3U) {
            return std::nullopt;
        }
        red = numbers[0];
        green = numbers[1];
        blue = numbers[2];
    }
    return (0.2126 * red + 0.7152 * green + 0.0722 * blue) / 255.0;
}

bool is_dark(const Colors& colors, const bool prefer_dark) {
    auto background = colors.find("window_bg_color");
    if (background == colors.end()) {
        background = colors.find("theme_bg_color");
    }
    if (background == colors.end()) {
        return prefer_dark;
    }
    const auto value = luminance(background->second);
    return value ? *value < 0.5 : prefer_dark;
}

std::string font_stylesheet(const Theme& theme) {
    const std::string mono = theme.mono_font.empty()
                                 ? std::string{fallback_mono}
                                 : quoted(theme.mono_font) + ", " + fallback_mono;
    return std::string{mono_classes} + " {\n  font-family: " + mono + ";\n}\n";
}

} // namespace theme
} // namespace ec
