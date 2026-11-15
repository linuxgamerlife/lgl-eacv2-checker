#pragma once

#include "core/theme.h"

#include <giomm/filemonitor.h>
#include <giomm/settings.h>
#include <gtkmm/cssprovider.h>
#include <gtkmm/settings.h>
#include <gtkmm/window.h>
#include <sigc++/sigc++.h>

#include <map>
#include <string>
#include <vector>

namespace ec {

void install_application_stylesheet();
void reload_application_stylesheet();

class ThemeWatcher final : public sigc::trackable {
  public:
    explicit ThemeWatcher(Gtk::Window& window);
    ~ThemeWatcher();
    ThemeWatcher(const ThemeWatcher&) = delete;
    ThemeWatcher& operator=(const ThemeWatcher&) = delete;

    [[nodiscard]] const theme::Theme& current() const { return theme_; }
    [[nodiscard]] std::string mono_family() const;
    sigc::signal<void()>& signal_changed() { return changed_signal_; }
    void queue_change();

  private:
    void watch();
    void watch_files();
    void queue();
    bool changed();
    void follow_desktop_without_portal();
    void apply(bool reload_user_css);
    [[nodiscard]] theme::Theme read() const;
    [[nodiscard]] std::string interface_string(const char* key) const;

    Gtk::Window& window_;
    theme::Theme theme_;
    Glib::RefPtr<Gtk::CssProvider> user_provider_;
    Glib::RefPtr<Gtk::CssProvider> font_provider_;
    Glib::RefPtr<Gio::Settings> interface_;
    Glib::RefPtr<Gtk::Settings> gtk_settings_;
    std::map<std::string, Glib::RefPtr<Gio::FileMonitor>> monitors_;
    sigc::connection timeout_;
    std::vector<sigc::connection> settings_connections_;
    std::vector<gulong> style_handlers_;
    sigc::signal<void()> changed_signal_;
};

} // namespace ec
