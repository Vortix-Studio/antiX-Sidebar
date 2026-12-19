#ifndef WEATHER_WIDGET_H
#define WEATHER_WIDGET_H

#include <gtk/gtk.h>

#include <atomic>
#include <memory>
#include <string>

#include "open_meteo_client.h"

class WeatherWidget {
public:
    static WeatherWidget* new_widget();

    GtkWidget* get_container() const {
        return container;
    }

    void set_language(const std::string& lang);
    void set_city(const char* city);
    void refresh();
    void render_status_label();
    void free_resources();

    // Current panel state. set_language() uses this to update
    // lbl_condition with the appropriate text for the selected language.
    enum class Status {
        Waiting,
        Loading,
        EnterLocation,
        NotAvailable,
        Weather,
        Error
    };

    // These members are also accessed by free callbacks in weather_widget.cpp.
    GtkWidget* container = nullptr;
    std::string language = "it";
    std::string current_city;
    Status status = Status::Waiting;
    std::string last_condition;  // Short condition, e.g. "Clear".
    std::string last_detail;     // Full text displayed in lbl_condition.

private:
    WeatherWidget() = default;

    void set_weather_icon(const std::string& condition);
    void render_temperature_labels();
    void update_header_title();

    // Layout based on the mockup:
    //  [Weather                       📍 ↻]
    //  [large icon | 18°C / condition / ↑↓]
    //  ─────────────────────────────────────
    //  [📍 Rome, IT]  (for display only)
    GtkWidget* lbl_title = nullptr;      // Header title, e.g. "Weather".
    GtkWidget* lbl_temp = nullptr;
    GtkWidget* lbl_hi_lo = nullptr;      // High/low row.
    GtkWidget* lbl_condition = nullptr;
    GtkWidget* lbl_emoji = nullptr;
    // GtkWidget* lbl_location = nullptr; // City name displayed in the bottom row.
    // GtkWidget* city_row = nullptr;     // Display-only box containing the pin and city.
    GtkWidget* btn_refresh = nullptr;    // Refresh button.
    GtkWidget* btn_city = nullptr;       // Location button.

    // Values derived from the weather response.
    bool has_hi_lo = false;
    double temp_hi = 0.0;
    double temp_lo = 0.0;
    double last_temp = 0.0;

    OpenMeteoClient client;
    std::shared_ptr<std::atomic<bool>> alive;
};

#endif // WEATHER_WIDGET_H
