#ifndef THEME_MANAGER_H
#define THEME_MANAGER_H

#include <gtk/gtk.h>
#include <libintl.h>
#include <string>
#include <vector>

#define ANTIX_GETTEXT_DOMAIN "antix-sidebar"
#define _(s) dgettext(ANTIX_GETTEXT_DOMAIN, s)

class ThemeManager {
public:
    struct ThemeInfo {
        std::string id;    // Filename without the extension (e.g. "dark-navy")
        std::string path;  // Full path to the .css file
        std::string name;  // Human-readable name, extracted from the first CSS comment
    };

    // Theme directories: ANTIX_SIDEBAR_THEMES_DIR environment variable,
    // then paths relative to the executable, followed by system paths.
    static std::string themes_dir();

    // Apply a CSS file at screen level (to all windows in the process).
    // Replaces the previous theme without accumulating providers.
    static bool apply_css_file(const std::string& css_path);

    // Apply a theme by ID; an empty ID uses the saved theme, then the default.
    static bool apply_theme(const std::string& theme_id);

    static const std::vector<ThemeInfo>& get_available_themes();
    static std::string get_default_theme_id();
    static std::string get_current_theme_id();

    // Temporarily suspend the screen-level theme.
    // Useful for displaying GtkFileChooser and dialogs with the system theme:
    // detach removes the active provider, and reattach adds it back.
    // Both methods are idempotent.
    static void detach_screen_provider();
    static void reattach_screen_provider();
    static bool provider_detached();

    // Persist the theme ID (~/.config/antix-sidebar/theme.conf).
    static std::string load_saved_theme_id();
    static void        save_theme_id(const std::string& theme_id);

    // Current language derived from $LANG ("it", "en", ...).
    static std::string current_language();

private:
    // No instances: this class is entirely static.
    ThemeManager() = delete;

    static std::string extract_theme_name(const std::string& css_raw);
};

#endif // THEME_MANAGER_H
