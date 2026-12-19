#include "audio_control_widget.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>
#include <cstring>

#include "../i18n.h"

namespace {

std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }

    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::vector<std::string> split(const std::string& text, char delimiter) {
    std::vector<std::string> parts;
    std::stringstream stream(text);
    std::string part;

    while (std::getline(stream, part, delimiter)) {
        parts.push_back(part);
    }

    return parts;
}

bool parse_double(const std::string& text, double& value) {
    if (text.empty()) {
        return false;
    }

    char* end = nullptr;
    value = std::strtod(text.c_str(), &end);

    return end != text.c_str() && *end == '\0';
}

// Run a program directly, without parsing a command-line string.
bool run_command(const gchar* const argv[],
                 gchar** standardOutput,
                 gint* exitStatus) {
    GError* error = nullptr;
    gchar* output = nullptr;
    gint status = 0;

    const gboolean spawned = g_spawn_sync(
        nullptr,
        const_cast<gchar**>(argv),
        nullptr,
        G_SPAWN_SEARCH_PATH,
        nullptr,
        nullptr,
        standardOutput ? &output : nullptr,
        nullptr,
        &status,
        &error);

    if (!spawned) {
        g_warning("Failed to start command: %s",
                  error ? error->message : "unknown error");
        g_clear_error(&error);
        g_free(output);
        return false;
    }

    if (standardOutput) {
        *standardOutput = output;
    } else {
        g_free(output);
    }

    if (exitStatus) {
        *exitStatus = status;
    }

    return true;
}

void set_label(GtkWidget* label,
               std::string& previous,
               const std::string& value) {
    if (label && value != previous) {
        gtk_label_set_text(GTK_LABEL(label), value.c_str());
        previous = value;
    }
}

void set_volume_label(GtkWidget* label, double volume) {
    if (!label) {
        return;
    }

    const int percent = static_cast<int>(
        std::clamp(volume, 0.0, 1.0) * 100.0 + 0.5);

    const std::string text = std::to_string(percent) + "%";
    gtk_label_set_text(GTK_LABEL(label), text.c_str());
}

bool get_first_sink_input_id(unsigned& id) {
    const gchar* const argv[] = {
        "pactl", "list", "short", "sink-inputs", nullptr
    };

    gchar* output = nullptr;
    gint status = 0;

    if (!run_command(argv, &output, &status) || status != 0 || !output) {
        g_free(output);
        return false;
    }

    std::istringstream rows(output);
    g_free(output);

    std::string line;

    while (std::getline(rows, line)) {
        std::istringstream columns(line);

        if (columns >> id) {
            return true;
        }
    }

    return false;
}

bool get_current_player_volume(double& volume) {
    unsigned id = 0;
    if (!get_first_sink_input_id(id)) {
        return false;
    }

    const std::string idText = std::to_string(id);
    const gchar* const argv[] = {
        "pactl", "get-sink-input-volume", idText.c_str(), nullptr
    };

    gchar* output = nullptr;
    gint status = 0;

    if (!run_command(argv, &output, &status) || status != 0 || !output) {
        g_free(output);
        return false;
    }

    // Example output: "Volume: front-left: ... / 65% / ..."
    char* percent = std::strchr(output, '%');
    if (!percent) {
        g_free(output);
        return false;
    }

    char* start = percent;
    while (start > output && *(start - 1) >= '0' && *(start - 1) <= '9') {
        --start;
    }

    if (start == percent) {
        g_free(output);
        return false;
    }

    const double value = std::strtod(start, nullptr);
    g_free(output);

    volume = std::clamp(value / 100.0, 0.0, 1.0);
    return true;
}

bool set_all_players_volume(double volume) {
    const gchar* const listArgv[] = {
        "pactl", "list", "short", "sink-inputs", nullptr
    };

    gchar* output = nullptr;
    gint status = 0;

    if (!run_command(listArgv, &output, &status) || status != 0 || !output) {
        g_free(output);
        return false;
    }

    std::istringstream rows(output);
    g_free(output);

    const int percent = static_cast<int>(
        std::clamp(volume, 0.0, 1.0) * 100.0 + 0.5);

    bool found = false;
    bool succeeded = true;
    std::string line;

    while (std::getline(rows, line)) {
        std::istringstream columns(line);
        unsigned id = 0;

        if (!(columns >> id)) {
            continue;
        }

        found = true;

        const std::string idText = std::to_string(id);
        const std::string volumeText = std::to_string(percent) + "%";
        const gchar* const setArgv[] = {
            "pactl", "set-sink-input-volume",
            idText.c_str(), volumeText.c_str(), nullptr
        };

        gint commandStatus = 0;
        if (!run_command(setArgv, nullptr, &commandStatus) ||
            commandStatus != 0) {
            succeeded = false;
        }
    }

    return found && succeeded;
}

} // namespace

AudioControlWidget* AudioControlWidget::create() {
    auto* self = new AudioControlWidget();

    self->container = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_name(self->container, "audio-widget");

    self->lbl_heading = gtk_label_new(_("Audio Control"));
    gtk_widget_set_name(self->lbl_heading, "audio-heading");
    gtk_widget_set_halign(self->lbl_heading, GTK_ALIGN_START);
    gtk_box_pack_start(
        GTK_BOX(self->container), self->lbl_heading, FALSE, FALSE, 0);

    GtkWidget* trackRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_name(trackRow, "audio-track-row");

    GtkWidget* artwork = gtk_label_new("♫");
    gtk_widget_set_size_request(artwork, 50, 50);
    gtk_box_pack_start(GTK_BOX(trackRow), artwork, FALSE, FALSE, 0);

    GtkWidget* metadata = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(metadata, TRUE);

    self->lbl_song = gtk_label_new(_("No track"));
    self->lbl_artist = gtk_label_new("");
    self->lbl_album = gtk_label_new("");

    GtkWidget* labels[] = {
        self->lbl_song,
        self->lbl_artist,
        self->lbl_album
    };

    for (GtkWidget* label : labels) {
        gtk_widget_set_halign(label, GTK_ALIGN_START);
        gtk_label_set_ellipsize(
            GTK_LABEL(label), PANGO_ELLIPSIZE_END);
        gtk_label_set_single_line_mode(GTK_LABEL(label), TRUE);
        gtk_box_pack_start(GTK_BOX(metadata), label, FALSE, FALSE, 0);
    }

    gtk_box_pack_start(GTK_BOX(trackRow), metadata, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(self->container), trackRow, FALSE, FALSE, 0);

    self->progress_playback = gtk_progress_bar_new();
    gtk_widget_set_name(self->progress_playback, "audio-progress");
    gtk_box_pack_start(
        GTK_BOX(self->container),
        self->progress_playback,
        FALSE,
        FALSE,
        0);

    GtkWidget* controls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(controls, GTK_ALIGN_CENTER);

    self->btn_prev = gtk_button_new_with_label("⏮");
    self->btn_play_pause = gtk_button_new_with_label("▶");
    self->btn_stop = gtk_button_new_with_label("■");
    self->btn_next = gtk_button_new_with_label("⏭");

    gtk_widget_set_name(self->btn_prev, "audio-prev-button");
    gtk_widget_set_name(self->btn_play_pause, "audio-play-button");
    gtk_widget_set_name(self->btn_stop, "audio-stop-button");
    gtk_widget_set_name(self->btn_next, "audio-next-button");

    GtkWidget* buttons[] = {
        self->btn_prev,
        self->btn_play_pause,
        self->btn_stop,
        self->btn_next
    };

    for (GtkWidget* button : buttons) {
        gtk_button_set_relief(GTK_BUTTON(button), GTK_RELIEF_NONE);
        gtk_box_pack_start(GTK_BOX(controls), button, FALSE, FALSE, 0);
    }

    gtk_widget_set_tooltip_text(self->btn_prev, _("Previous track"));
    gtk_widget_set_tooltip_text(self->btn_play_pause, _("Play or pause"));
    gtk_widget_set_tooltip_text(self->btn_stop, _("Stop playback"));
    gtk_widget_set_tooltip_text(self->btn_next, _("Next track"));

    g_signal_connect(
        self->btn_prev, "clicked",
        G_CALLBACK(on_previous_clicked), self);
    g_signal_connect(
        self->btn_play_pause, "clicked",
        G_CALLBACK(on_play_pause_clicked), self);
    g_signal_connect(
        self->btn_stop, "clicked",
        G_CALLBACK(on_stop_clicked), self);
    g_signal_connect(
        self->btn_next, "clicked",
        G_CALLBACK(on_next_clicked), self);

    gtk_box_pack_start(GTK_BOX(self->container), controls, FALSE, FALSE, 0);

    GtkWidget* volumeRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    self->icon_volume = gtk_label_new("🔊");
    gtk_widget_set_tooltip_text(self->icon_volume, _("Volume"));
    gtk_box_pack_start(
        GTK_BOX(volumeRow), self->icon_volume, FALSE, FALSE, 0);

    self->progress_volume = gtk_scale_new_with_range(
        GTK_ORIENTATION_HORIZONTAL, 0.0, 1.0, 0.01);
    gtk_widget_set_name(self->progress_volume, "audio-volume");
    gtk_widget_set_hexpand(self->progress_volume, TRUE);
    gtk_scale_set_draw_value(GTK_SCALE(self->progress_volume), FALSE);

    self->lbl_volume = gtk_label_new("0%");
    gtk_widget_set_size_request(self->lbl_volume, 40, -1);
    gtk_widget_set_halign(self->lbl_volume, GTK_ALIGN_END);

    // Read the volume before connecting the signal so initialization does not
    // invoke on_volume_changed().
    double initialVolume = 0.0;
    get_current_player_volume(initialVolume);

    gtk_range_set_value(
        GTK_RANGE(self->progress_volume), initialVolume);
    set_volume_label(self->lbl_volume, initialVolume);

    g_signal_connect(
        self->progress_volume,
        "value-changed",
        G_CALLBACK(on_volume_changed),
        self);

    gtk_box_pack_start(
        GTK_BOX(volumeRow), self->progress_volume, TRUE, TRUE, 0);
    gtk_box_pack_start(
        GTK_BOX(volumeRow), self->lbl_volume, FALSE, FALSE, 0);
    gtk_box_pack_start(
        GTK_BOX(self->container), volumeRow, FALSE, FALSE, 0);

    g_signal_connect(
        self->container, "map", G_CALLBACK(on_map), self);
    g_signal_connect(
        self->container, "unmap", G_CALLBACK(on_unmap), self);

    self->update();
    if (gtk_widget_get_mapped(self->container)) {
        self->schedule_timer(self->last_status == "Playing" ? 3 : 15);
    }
    return self;
}

std::string AudioControlWidget::read_playerctl_metadata() {
    if (!playerctl_available) {
        return "";
    }

    const gchar* const argv[] = {
        "playerctl",
        "metadata",
        "--format",
        "{{status}}|{{title}}|{{artist}}|{{album}}|{{position}}|{{mpris:length}}",
        nullptr
    };

    GError* error = nullptr;
    gchar* output = nullptr;
    gint status = 0;

    const gboolean spawned = g_spawn_sync(
        nullptr,
        const_cast<gchar**>(argv),
        nullptr,
        static_cast<GSpawnFlags>(G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL),
        nullptr,
        nullptr,
        &output,
        nullptr,
        &status,
        &error);

    if (!spawned) {
        if (error && error->domain == G_SPAWN_ERROR && error->code == G_SPAWN_ERROR_NOENT) {
            playerctl_available = false;
            stop_timer();
        }
        g_clear_error(&error);
        g_free(output);
        return "";
    }

    std::string result;
    if (status == 0 && output) {
        result = trim(output);
    }

    g_free(output);
    return result;
}

void AudioControlWidget::run_playerctl(const char* action) {
    const gchar* const argv[] = {"playerctl", action, nullptr};
    gint status = 0;

    if (!run_command(argv, nullptr, &status) || status != 0) {
        g_warning("playerctl command failed: %s", action);
    }
}

void AudioControlWidget::schedule_timer(guint interval_seconds) {
    if (!alive || !playerctl_available) {
        return;
    }
    if (update_timer_id != 0 && current_interval_sec == interval_seconds) {
        return;
    }
    stop_timer();
    current_interval_sec = interval_seconds;
    update_timer_id = g_timeout_add_seconds(
        interval_seconds, on_update_tick, this);
}

void AudioControlWidget::stop_timer() {
    if (update_timer_id != 0) {
        g_source_remove(update_timer_id);
        update_timer_id = 0;
    }
    current_interval_sec = 0;
}

void AudioControlWidget::on_map(GtkWidget*, gpointer data) {
    auto* self = static_cast<AudioControlWidget*>(data);
    if (!self || !self->alive) {
        return;
    }
    self->update();
}

void AudioControlWidget::on_unmap(GtkWidget*, gpointer data) {
    auto* self = static_cast<AudioControlWidget*>(data);
    if (!self || !self->alive) {
        return;
    }
    self->stop_timer();
}

void AudioControlWidget::set_language(const std::string& lang) {
    language = lang;

    if (lbl_heading) {
        gtk_label_set_text(GTK_LABEL(lbl_heading), _("Audio Control"));
    }

    if (btn_prev) {
        gtk_widget_set_tooltip_text(btn_prev, _("Previous track"));
    }
    if (btn_play_pause) {
        gtk_widget_set_tooltip_text(btn_play_pause, _("Play or pause"));
    }
    if (btn_stop) {
        gtk_widget_set_tooltip_text(btn_stop, _("Stop playback"));
    }
    if (btn_next) {
        gtk_widget_set_tooltip_text(btn_next, _("Next track"));
    }
    if (icon_volume) {
        gtk_widget_set_tooltip_text(icon_volume, _("Volume"));
    }

    last_title.clear();
    update();
}

void AudioControlWidget::on_play_pause_clicked(GtkButton*, gpointer data) {
    auto* self = static_cast<AudioControlWidget*>(data);
    if (self && self->alive) {
        self->run_playerctl("play-pause");
        self->update();
    }
}

void AudioControlWidget::on_previous_clicked(GtkButton*, gpointer data) {
    auto* self = static_cast<AudioControlWidget*>(data);
    if (self && self->alive) {
        self->run_playerctl("previous");
        self->update();
    }
}

void AudioControlWidget::on_next_clicked(GtkButton*, gpointer data) {
    auto* self = static_cast<AudioControlWidget*>(data);
    if (self && self->alive) {
        self->run_playerctl("next");
        self->update();
    }
}

void AudioControlWidget::on_stop_clicked(GtkButton*, gpointer data) {
    auto* self = static_cast<AudioControlWidget*>(data);
    if (self && self->alive) {
        self->run_playerctl("stop");
        self->update();
    }
}

void AudioControlWidget::on_volume_changed(GtkRange* range, gpointer data) {
    auto* self = static_cast<AudioControlWidget*>(data);
    if (!self || !self->alive) {
        return;
    }

    const double volume = gtk_range_get_value(range);
    set_volume_label(self->lbl_volume, volume);

    if (!set_all_players_volume(volume)) {
        g_warning("Failed to set audio volume using pactl");
    }
}

gboolean AudioControlWidget::on_update_tick(gpointer data) {
    auto* self = static_cast<AudioControlWidget*>(data);
    if (!self || !self->alive) {
        return G_SOURCE_REMOVE;
    }

    self->update();
    return G_SOURCE_CONTINUE;
}

void AudioControlWidget::update() {
    if (!alive) {
        return;
    }

    const std::string metadata = read_playerctl_metadata();

    if (metadata.empty()) {
        set_label(lbl_song, last_title, _("No track"));
        set_label(lbl_artist, last_artist, "");
        set_label(lbl_album, last_album, "");

        if (btn_play_pause && last_status != "Stopped") {
            gtk_button_set_label(GTK_BUTTON(btn_play_pause), "▶");
            last_status = "Stopped";
        }

        if (progress_playback && last_fraction != 0.0) {
            gtk_progress_bar_set_fraction(
                GTK_PROGRESS_BAR(progress_playback), 0.0);
            last_fraction = 0.0;
        }
        if (gtk_widget_get_mapped(container)) {
            schedule_timer(15);
        }
        return;
    }

    const auto parts = split(metadata, '|');
    const auto field = [&parts](std::size_t index) -> std::string {
        return index < parts.size() ? parts[index] : "";
    };

    const std::string status = field(0);
    const std::string title = field(1);
    const std::string artist = field(2);
    const std::string album = field(3);

    set_label(lbl_song, last_title, title.empty() ? _("No track") : title);
    set_label(lbl_artist, last_artist, artist);
    set_label(lbl_album, last_album, album);

    if (btn_play_pause && status != last_status) {
        gtk_button_set_label(
            GTK_BUTTON(btn_play_pause),
            status == "Playing" ? "⏸" : "▶");
        last_status = status;
    }

    double position = 0.0;
    double lengthUs = 0.0;

    if (progress_playback &&
        status == "Playing" &&
        parse_double(field(4), position) &&
        parse_double(field(5), lengthUs) &&
        lengthUs > 0.0) {
        const double fraction = std::clamp(position / (lengthUs / 1000000.0), 0.0, 1.0);
        if (std::abs(fraction - last_fraction) > 0.002) {
            gtk_progress_bar_set_fraction(
                GTK_PROGRESS_BAR(progress_playback), fraction);
            last_fraction = fraction;
        }
    } else if (progress_playback && status != "Playing" && last_fraction != 0.0) {
        gtk_progress_bar_set_fraction(
            GTK_PROGRESS_BAR(progress_playback), 0.0);
        last_fraction = 0.0;
    }

    if (gtk_widget_get_mapped(container)) {
        schedule_timer(status == "Playing" ? 3 : 15);
    }
}

void AudioControlWidget::free_resources() {
    if (!alive) {
        return;
    }

    alive = false;

    if (update_timer_id != 0) {
        g_source_remove(update_timer_id);
        update_timer_id = 0;
    }

    delete this;
}
