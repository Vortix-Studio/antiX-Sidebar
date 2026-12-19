#include "open_meteo_client.h"

#include <curl/curl.h>
#include <glib.h>

#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

const char* USER_AGENT = "antiX-Sidebar/1.0 (Linux; x86_64)";
const char* BASE_URL = "https://wttr.in/";
std::once_flag curlInit;

// wttr.in custom format. The literal "\n" sequences are interpreted by wttr.in.
const std::string FORMAT_STRING = "%C|%t|%f|%h|%w|%P|%p|%u|%c|%l";

struct TransferCtx {
    std::string* body;
    std::atomic<bool>* cancel;
};

size_t writeCb(char* ptr, size_t size, size_t nmemb, void* user) {
    auto* ctx = static_cast<TransferCtx*>(user);
    const size_t bytes = size * nmemb;

    if (ctx->cancel &&
        ctx->cancel->load(std::memory_order_relaxed)) {
        return 0;
    }

    ctx->body->append(ptr, bytes);
    return bytes;
}

int progressCb(void* user,
               curl_off_t /* downloadTotal */,
               curl_off_t /* downloaded */,
               curl_off_t /* uploadTotal */,
               curl_off_t /* uploaded */) {
    auto* cancel = static_cast<std::atomic<bool>*>(user);
    return cancel->load(std::memory_order_relaxed) ? 1 : 0;
}

bool httpGet(const std::string& url,
             std::string& body,
             std::atomic<bool>& cancel,
             std::string& err) {
    std::call_once(curlInit, [] {
        curl_global_init(CURL_GLOBAL_DEFAULT);
    });

    CURL* curl = curl_easy_init();
    if (!curl) {
        err = "CURL initialization failed";
        return false;
    }

    TransferCtx ctx{&body, &cancel};

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, USER_AGENT);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);

    // Allow cancellation while the transfer is in progress.
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progressCb);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &cancel);

    const CURLcode res = curl_easy_perform(curl);

    long httpCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
    curl_easy_cleanup(curl);

    if (cancel.load(std::memory_order_relaxed)) {
        err = "Request cancelled";
        return false;
    }

    if (res != CURLE_OK) {
        err = curl_easy_strerror(res);
        return false;
    }

    if (httpCode != 200) {
        err = "HTTP error " + std::to_string(httpCode);
        return false;
    }

    return true;
}

std::string urlEncode(const std::string& value) {
    std::call_once(curlInit, [] {
        curl_global_init(CURL_GLOBAL_DEFAULT);
    });

    CURL* curl = curl_easy_init();
    if (!curl) {
        return value;
    }

    char* output =
        curl_easy_escape(curl, value.c_str(), static_cast<int>(value.length()));

    std::string result = output ? output : value;

    if (output) {
        curl_free(output);
    }

    curl_easy_cleanup(curl);
    return result;
}

std::string trim(const std::string& s) {
    const size_t begin = s.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) {
        return "";
    }

    const size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(begin, end - begin + 1);
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t start = 0;

    while (true) {
        const size_t pos = s.find(sep, start);

        if (pos == std::string::npos) {
            out.push_back(trim(s.substr(start)));
            break;
        }

        out.push_back(trim(s.substr(start, pos - start)));
        start = pos + 1;
    }

    return out;
}

// Extract the first number from strings such as "+13°C", "↖18km/h", or "72%".
double firstNumber(const std::string& s, bool* ok) {
    *ok = false;

    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);

        if (std::isdigit(c) ||
            (c == '-' && i + 1 < s.size() &&
             std::isdigit(static_cast<unsigned char>(s[i + 1])))) {
            char* end = nullptr;
            const double value = std::strtod(s.c_str() + i, &end);

            if (end != s.c_str() + i) {
                *ok = true;
                return value;
            }
        }
    }

    return 0.0;
}

} // namespace

OpenMeteoClient::OpenMeteoClient()
    : m_state(std::make_shared<SharedState>()) {}

OpenMeteoClient::~OpenMeteoClient() {
    cancel();
}

void OpenMeteoClient::cancel() {
    if (m_state) {
        m_state->cancelled.store(true, std::memory_order_relaxed);
    }
}

bool OpenMeteoClient::busy() const {
    return m_state &&
           m_state->busy.load(std::memory_order_relaxed);
}

std::string OpenMeteoClient::condition_to_icon(
    const std::string& condition,
    const std::string& emoji) {
    // Convert to lowercase so English wttr.in condition names are recognized too.
    std::string lowercase;
    lowercase.reserve(condition.size());

    for (char c : condition) {
        lowercase += static_cast<char>(
            std::tolower(static_cast<unsigned char>(c)));
    }

    auto has = [&lowercase](std::initializer_list<const char*> keys) {
        for (const char* key : keys) {
            if (lowercase.find(key) != std::string::npos) {
                return true;
            }
        }
        return false;
    };

    if (has({"temporale", "thunder", "⛈"})) {
        return "thunderstorm.png";
    }

    if (has({"neve", "nevicata", "granelli", "snow", "❄", "🌨"})) {
        return "snow.png";
    }

    if (has({"pioggia", "pioggerella", "pioviggin", "rovesci",
             "rain", "drizzle", "shower", "🌧", "☔"})) {
        return "rain.png";
    }

    if (has({"nebbia", "fog", "coperto", "overcast",
             "nuvol", "cloud", "🌫"})) {
        return "cloudy.png";
    }

    if (has({"sereno", "sole", "clear", "sunny",
             "☀", "☼", "🌞"})) {
        return "clear.png";
    }

    // Fall back to the %c emoji field.
    if (emoji.find("☀") != std::string::npos ||
        emoji.find("☼") != std::string::npos) {
        return "clear.png";
    }

    if (emoji.find("⛈") != std::string::npos) {
        return "thunderstorm.png";
    }

    if (emoji.find("🌧") != std::string::npos ||
        emoji.find("☔") != std::string::npos ||
        emoji.find("🌦") != std::string::npos) {
        return "rain.png";
    }

    if (emoji.find("❄") != std::string::npos ||
        emoji.find("🌨") != std::string::npos) {
        return "snow.png";
    }

    if (emoji.find("☁") != std::string::npos ||
        emoji.find("🌫") != std::string::npos) {
        return "cloudy.png";
    }

    return "partly_cloudy.png";
}

void OpenMeteoClient::fetch(const std::string& query, Callback cb) {
    if (!cb) {
        return;
    }

    if (m_state->busy.exchange(true, std::memory_order_acq_rel)) {
        cb(WeatherData{}, "A request is already in progress");
        return;
    }

    m_state->cancelled.store(false, std::memory_order_relaxed);

    auto state = m_state;
    const std::string q = query;

    std::thread worker([state, q, cb]() {
        auto notify = [state, cb](WeatherData data, std::string error) {
            struct Payload {
                std::shared_ptr<SharedState> state;
                Callback callback;
                WeatherData data;
                std::string error;
            };

            auto* payload =
                new Payload{state, cb, std::move(data), std::move(error)};

            g_idle_add(
                +[](gpointer p) -> gboolean {
                    auto* pl = static_cast<Payload*>(p);

                    // Clear the busy flag before invoking the callback so that
                    // the callback can immediately start another request.
                    pl->state->busy.store(false, std::memory_order_release);

                    if (!pl->state->cancelled.load(
                            std::memory_order_relaxed)) {
                        pl->callback(pl->data, pl->error);
                    }

                    delete pl;
                    return G_SOURCE_REMOVE;
                },
                payload);
        };

        if (state->cancelled.load(std::memory_order_relaxed)) {
            state->busy.store(false, std::memory_order_release);
            return;
        }

        // wttr.in resolves the location directly; no separate geocoding request
        // is needed.
        const std::string url =
            std::string(BASE_URL) + urlEncode(q) +
            "?lang=it&format=" + urlEncode(FORMAT_STRING);

        std::string body;
        std::string error;

        if (!httpGet(url, body, state->cancelled, error)) {
            notify(WeatherData{}, "wttr.in request failed: " + error);
            return;
        }

        if (body.find("Unknown location") != std::string::npos ||
            body.find("Sorry") != std::string::npos ||
            body.find("<html") != std::string::npos ||
            body.find("<!DOCTYPE") != std::string::npos) {
            notify(WeatherData{}, "Location '" + q + "' not found");
            return;
        }

        // With the custom format, the response should contain one data line.
        std::string parseLine = body;
        while (!parseLine.empty() &&
               (parseLine.back() == '\n' || parseLine.back() == '\r')) {
            parseLine.pop_back();
        }

        // Field order: 0 %C | 1 %t | 2 %f | 3 %h | 4 %w | 5 %P |
        //              6 %p | 7 %u | 8 %c | 9 %l
        const std::vector<std::string> fields = split(parseLine, '|');

        if (fields.size() < 10) {
            notify(WeatherData{}, "Unexpected response from wttr.in");
            return;
        }

        bool ok = false;
        WeatherData data;
        data.valid = true;
        data.location = fields[9];
        data.condition = fields[0];
        data.emoji = fields[8];
        data.temp_c =
            static_cast<int>(std::round(firstNumber(fields[1], &ok)));
        data.feels_like_c =
            static_cast<int>(std::round(firstNumber(fields[2], &ok)));
        data.humidity =
            static_cast<int>(std::round(firstNumber(fields[3], &ok)));
        data.wind_kmh =
            static_cast<int>(std::round(firstNumber(fields[4], &ok)));
        data.pressure_hpa =
            static_cast<int>(std::round(firstNumber(fields[5], &ok)));
        data.precip_mm =
            static_cast<int>(std::round(firstNumber(fields[6], &ok)));
        data.uv_index = fields[7];
        data.icon = condition_to_icon(data.condition, data.emoji);

        notify(std::move(data), "");
    });

    worker.detach();
}
