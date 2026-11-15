#include "ui/theme_watcher.h"

#include <adwaita.h>
#include <giomm/file.h>
#include <giomm/settingsschemasource.h>
#include <glibmm/fileutils.h>
#include <glibmm/main.h>
#include <glibmm/miscutils.h>
#include <gtkmm/styleprovider.h>

#include <algorithm>
#include <cctype>
#include <iterator>

namespace ec {
namespace {

constexpr unsigned int debounce_ms = 200;

Glib::RefPtr<Gtk::CssProvider>& application_provider() {
    static Glib::RefPtr<Gtk::CssProvider> provider;
    return provider;
}

Glib::RefPtr<Gtk::CssProvider> create_provider(const unsigned int priority) {
    auto provider = Gtk::CssProvider::create();
    provider->signal_parsing_error().connect(
        [](const Glib::RefPtr<const Gtk::CssSection>&, const Glib::Error&) {});
    Gtk::StyleProvider::add_provider_for_display(Gdk::Display::get_default(), provider, priority);
    return provider;
}

bool ends_with(const std::string& text, const std::string& suffix) {
    return text.size() >= suffix.size() &&
           text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

void style_manager_changed(GObject*, GParamSpec*, gpointer watcher) {
    static_cast<ThemeWatcher*>(watcher)->queue_change();
}

} // namespace

void install_application_stylesheet() {
    adw_init();
    auto provider = Gtk::CssProvider::create();
    provider->signal_parsing_error().connect(
        [](const Glib::RefPtr<const Gtk::CssSection>& section, const Glib::Error& error) {
            g_warning("style.css:%u: %s",
                      section ? static_cast<unsigned>(
                                    section->get_start_location().get_lines() + 1)
                              : 0U,
                      error.what());
        });
    provider->load_from_resource("/com/linuxgamerlife/ec/style.css");
    Gtk::StyleProvider::add_provider_for_display(
        Gdk::Display::get_default(), provider, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    application_provider() = provider;
}

void reload_application_stylesheet() {
    if (application_provider()) {
        application_provider()->load_from_resource("/com/linuxgamerlife/ec/style.css");
    }
}

ThemeWatcher::ThemeWatcher(Gtk::Window& window)
    : window_(window), user_provider_(create_provider(GTK_STYLE_PROVIDER_PRIORITY_USER)),
      font_provider_(create_provider(GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1)) {
    watch();
    apply(false);
}

ThemeWatcher::~ThemeWatcher() {
    timeout_.disconnect();
    for (auto& connection : settings_connections_) {
        connection.disconnect();
    }
    auto* manager = adw_style_manager_get_default();
    for (const auto handler : style_handlers_) {
        g_signal_handler_disconnect(manager, handler);
    }
}

std::string ThemeWatcher::mono_family() const {
    return theme_.mono_font.empty() ? std::string{"monospace"} : theme_.mono_font;
}

void ThemeWatcher::queue_change() {
    queue();
}

void ThemeWatcher::watch() {
    auto* manager = adw_style_manager_get_default();
    for (const char* signal : {"notify::dark", "notify::accent-color"}) {
        style_handlers_.push_back(
            g_signal_connect(manager, signal, G_CALLBACK(style_manager_changed), this));
    }

    const auto source = Gio::SettingsSchemaSource::get_default();
    if (source && source->lookup("org.gnome.desktop.interface", true)) {
        interface_ = Gio::Settings::create("org.gnome.desktop.interface");
        settings_connections_.push_back(
            interface_->signal_changed().connect([this](const Glib::ustring&) { queue(); }));
    }

    gtk_settings_ = Gtk::Settings::get_default();
    if (gtk_settings_) {
        settings_connections_.push_back(
            gtk_settings_->property_gtk_theme_name().signal_changed().connect(
                [this] { queue(); }));
        settings_connections_.push_back(
            gtk_settings_->property_gtk_application_prefer_dark_theme().signal_changed().connect(
                [this] { queue(); }));
    }
    watch_files();
}

void ThemeWatcher::watch_files() {
    const auto config = Glib::get_user_config_dir();
    std::vector<std::string> folders{Glib::build_filename(config, "gtk-4.0")};
    const auto paths = theme::gtk_css_paths(config);
    std::ranges::transform(paths, std::back_inserter(folders),
                           [](const auto& path) { return Glib::path_get_dirname(path); });

    for (const auto& folder : folders) {
        if (monitors_.contains(folder)) {
            continue;
        }
        try {
            auto monitor = Gio::File::create_for_path(folder)->monitor_directory(
                Gio::FileMonitorFlags::WATCH_MOVES);
            monitor->signal_changed().connect(
                [this](const Glib::RefPtr<Gio::File>& file,
                       const Glib::RefPtr<Gio::File>& other, Gio::FileMonitor::Event) {
                    for (const auto& changed_file : {file, other}) {
                        if (changed_file && ends_with(changed_file->get_basename(), ".css")) {
                            queue();
                            return;
                        }
                    }
                });
            monitors_[folder] = monitor;
        } catch (const Glib::Error&) {
        }
    }
}

void ThemeWatcher::queue() {
    timeout_.disconnect();
    timeout_ =
        Glib::signal_timeout().connect(sigc::mem_fun(*this, &ThemeWatcher::changed), debounce_ms);
}

bool ThemeWatcher::changed() {
    watch_files();
    apply(true);
    return false;
}

std::string ThemeWatcher::interface_string(const char* key) const {
    if (!interface_) {
        return {};
    }
    const auto schema = interface_->property_settings_schema().get_value();
    return schema && schema->has_key(key) ? interface_->get_string(key).raw() : std::string{};
}

void ThemeWatcher::follow_desktop_without_portal() {
    auto* manager = adw_style_manager_get_default();
    if (adw_style_manager_get_system_supports_color_schemes(manager)) {
        return;
    }

    const auto settings = Gtk::Settings::get_default();
    std::string theme_name = settings->property_gtk_theme_name().get_value();
    std::ranges::transform(theme_name, theme_name.begin(), [](const unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    const bool dark = interface_string("color-scheme") == "prefer-dark" ||
                      settings->property_gtk_application_prefer_dark_theme().get_value() ||
                      ends_with(theme_name, "-dark");
    adw_style_manager_set_color_scheme(manager, dark ? ADW_COLOR_SCHEME_FORCE_DARK
                                                     : ADW_COLOR_SCHEME_DEFAULT);
}

theme::Theme ThemeWatcher::read() const {
    theme::Theme loaded_theme;
    loaded_theme.colors = theme::gtk_colors(theme::gtk_css_paths(Glib::get_user_config_dir()));
    loaded_theme.dark = theme::is_dark(
        loaded_theme.colors, adw_style_manager_get_dark(adw_style_manager_get_default()));
    loaded_theme.mono_font = theme::font_family(interface_string("monospace-font-name"));
    return loaded_theme;
}

void ThemeWatcher::apply(const bool reload_user_css) {
    follow_desktop_without_portal();
    theme_ = read();

    if (reload_user_css) {
        const auto user_css =
            Glib::build_filename(Glib::get_user_config_dir(), "gtk-4.0", "gtk.css");
        if (Glib::file_test(user_css, Glib::FileTest::IS_REGULAR)) {
            user_provider_->load_from_path(user_css);
        } else {
            user_provider_->load_from_string("");
        }
    }

    reload_application_stylesheet();
    font_provider_->load_from_string(theme::font_stylesheet(theme_));
    if (theme_.dark) {
        window_.add_css_class("dark");
    } else {
        window_.remove_css_class("dark");
    }
    changed_signal_.emit();
}

} // namespace ec
