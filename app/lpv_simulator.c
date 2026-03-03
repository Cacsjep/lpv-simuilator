/**
 * LPV Simulator - AXIS License Plate Verifier Event Simulator
 *
 * This ACAP application simulates ALPV (License Plate Verifier) events
 * for testing purposes. It provides a web interface to manually send
 * events or run in auto mode with random plates.
 *
 * Events:
 *   - ALPV.New: Initial detection of a new plate
 *   - ALPV.Update: Updated/refined plate detection
 */

#include <axsdk/axevent.h>
#include <civetweb.h>
#include <glib.h>
#include <glib-object.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>
#include <pthread.h>
#include <ctype.h>

#define WEB_PORT "8090"
#define TOPIC_ALPV_NEW "tnsaxis:CameraApplicationPlatform/ALPV.New"
#define TOPIC_ALPV_UPDATE "tnsaxis:CameraApplicationPlatform/ALPV.Update"

// Global state
static volatile sig_atomic_t app_running = 1;
static AXEventHandler *event_handler = NULL;
static GMainLoop *main_loop = NULL;
static struct mg_context *web_ctx = NULL;

// Auto mode state
static volatile int auto_mode_enabled = 0;
static int auto_interval_ms = 5000;
static pthread_t auto_thread;
static pthread_mutex_t auto_mutex = PTHREAD_MUTEX_INITIALIZER;

// Car ID counter (global, incrementing)
static volatile int global_car_id = 1000;

// Number of unique plates for auto mode (0-999)
#define NUM_SAMPLE_PLATES 1000

// Generate plate string from index (0-999)
static void generate_plate(int index, char *buffer, size_t bufsize) {
    int first = (index / 100) % 26;
    int second = (index / 10) % 26;
    int third = index % 10;
    int num = (index % 900) + 100;
    snprintf(buffer, bufsize, "%c%c%c%03d",
             'A' + first, 'A' + second, 'A' + third, num);
}

// Event IDs
static guint new_event_id = 0;
static guint update_event_id = 0;

// Signal handler
static void signal_handler(int sig) {
    (void)sig;
    app_running = 0;
    if (main_loop) {
        g_main_loop_quit(main_loop);
    }
}

// Declaration callback
static void declaration_complete(guint declaration, gpointer user_data) {
    guint *event_id = (guint *)user_data;
    *event_id = declaration;
    syslog(LOG_INFO, "Event declared with ID: %u", declaration);
}

// Helper to declare an ALPV event (New or Update)
static gboolean declare_alpv_event(const char *topic_name, guint *out_event_id, const char *default_car_state) {
    AXEventKeyValueSet *kvs = ax_event_key_value_set_new();

    // Topic namespace and keys
    ax_event_key_value_set_add_key_value(kvs, "topic0", "tnsaxis", "CameraApplicationPlatform",
                                         AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "topic1", "tnsaxis", topic_name,
                                         AX_VALUE_TYPE_STRING, NULL);

    // Data fields with default values
    gchar *text = "";
    gdouble confidence = 0.0;
    gchar *direction = "unknown";
    gchar *vehicle_color = "";
    gchar *vehicle_type = "";
    gint roi_id = 1;
    gint car_id = 0;
    gchar *car_state = (gchar *)default_car_state;
    gchar *country = "";
    gchar *region = "";
    gchar *region_code = "";
    gchar *iso3166_2 = "";
    gchar *view = "front";
    gint64 capture_timestamp = 0;
    gint consumed_time = 0;
    gint width = 0;
    gint height = 0;

    // Core fields
    ax_event_key_value_set_add_key_value(kvs, "text", NULL, &text, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "lpConfidence", NULL, &confidence, AX_VALUE_TYPE_DOUBLE, NULL);
    ax_event_key_value_set_add_key_value(kvs, "carMoveDirection", NULL, &direction, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "vehicleColor", NULL, &vehicle_color, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "vehicleType", NULL, &vehicle_type, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "roiID", NULL, &roi_id, AX_VALUE_TYPE_INT, NULL);
    ax_event_key_value_set_add_key_value(kvs, "carID", NULL, &car_id, AX_VALUE_TYPE_INT, NULL);
    ax_event_key_value_set_add_key_value(kvs, "carState", NULL, &car_state, AX_VALUE_TYPE_STRING, NULL);

    // Additional fields
    ax_event_key_value_set_add_key_value(kvs, "country", NULL, &country, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "region", NULL, &region, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "regionCode", NULL, &region_code, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "iso3166-2", NULL, &iso3166_2, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "view", NULL, &view, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "capture_timestamp", NULL, &capture_timestamp, AX_VALUE_TYPE_INT, NULL);
    ax_event_key_value_set_add_key_value(kvs, "consumedTime", NULL, &consumed_time, AX_VALUE_TYPE_INT, NULL);
    ax_event_key_value_set_add_key_value(kvs, "width", NULL, &width, AX_VALUE_TYPE_INT, NULL);
    ax_event_key_value_set_add_key_value(kvs, "height", NULL, &height, AX_VALUE_TYPE_INT, NULL);

    // Mark all as data fields
    ax_event_key_value_set_mark_as_data(kvs, "text", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "lpConfidence", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "carMoveDirection", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "vehicleColor", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "vehicleType", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "roiID", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "carID", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "carState", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "country", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "region", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "regionCode", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "iso3166-2", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "view", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "capture_timestamp", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "consumedTime", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "width", NULL, NULL);
    ax_event_key_value_set_mark_as_data(kvs, "height", NULL, NULL);

    GError *error = NULL;
    gboolean result = ax_event_handler_declare(event_handler, kvs, TRUE,
                                               out_event_id,
                                               declaration_complete, out_event_id,
                                               &error);

    ax_event_key_value_set_free(kvs);

    if (!result) {
        syslog(LOG_ERR, "Failed to declare %s event: %s",
               topic_name, error ? error->message : "Unknown error");
        if (error) g_error_free(error);
        return FALSE;
    }

    return TRUE;
}

// Declare ALPV.New event
static gboolean declare_new_event(void) {
    return declare_alpv_event("ALPV.New", &new_event_id, "new");
}

// Declare ALPV.Update event
static gboolean declare_update_event(void) {
    return declare_alpv_event("ALPV.Update", &update_event_id, "tracked");
}

// Event data structure for sending
typedef struct {
    const char *plate;
    const char *direction;
    double confidence;
    const char *vehicle_color;
    const char *vehicle_type;
    int car_id;
    const char *car_state;
    const char *country;
    const char *region;
    int width;
    int height;
    int consumed_time;
} LPVEventData;

// Send ALPV event with full data
static gboolean send_alpv_event_full(const char *event_type, const LPVEventData *data) {
    guint event_id = 0;

    if (strcmp(event_type, "new") == 0) {
        event_id = new_event_id;
    } else if (strcmp(event_type, "update") == 0) {
        event_id = update_event_id;
    } else {
        syslog(LOG_ERR, "Unknown event type: %s", event_type);
        return FALSE;
    }

    if (event_id == 0) {
        syslog(LOG_ERR, "Event not declared yet");
        return FALSE;
    }

    AXEventKeyValueSet *kvs = ax_event_key_value_set_new();
    gint roi_id = 1;
    gint64 capture_timestamp = (gint64)(g_get_real_time() / 1000); // milliseconds

    ax_event_key_value_set_add_key_value(kvs, "text", NULL, (gpointer)data->plate, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "lpConfidence", NULL, (gpointer)&data->confidence, AX_VALUE_TYPE_DOUBLE, NULL);
    ax_event_key_value_set_add_key_value(kvs, "carMoveDirection", NULL, (gpointer)data->direction, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "vehicleColor", NULL, (gpointer)data->vehicle_color, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "vehicleType", NULL, (gpointer)data->vehicle_type, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "roiID", NULL, &roi_id, AX_VALUE_TYPE_INT, NULL);
    ax_event_key_value_set_add_key_value(kvs, "carID", NULL, (gpointer)&data->car_id, AX_VALUE_TYPE_INT, NULL);
    ax_event_key_value_set_add_key_value(kvs, "carState", NULL, (gpointer)data->car_state, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "country", NULL, (gpointer)data->country, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "region", NULL, (gpointer)data->region, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "regionCode", NULL, (gpointer)"", AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "iso3166-2", NULL, (gpointer)"", AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "view", NULL, (gpointer)"front", AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(kvs, "capture_timestamp", NULL, &capture_timestamp, AX_VALUE_TYPE_INT, NULL);
    ax_event_key_value_set_add_key_value(kvs, "consumedTime", NULL, (gpointer)&data->consumed_time, AX_VALUE_TYPE_INT, NULL);
    ax_event_key_value_set_add_key_value(kvs, "width", NULL, (gpointer)&data->width, AX_VALUE_TYPE_INT, NULL);
    ax_event_key_value_set_add_key_value(kvs, "height", NULL, (gpointer)&data->height, AX_VALUE_TYPE_INT, NULL);

    GError *error = NULL;
    AXEvent *event = ax_event_new2(kvs, NULL);
    gboolean result = ax_event_handler_send_event(event_handler, event_id, event, &error);

    ax_event_free(event);
    ax_event_key_value_set_free(kvs);

    if (!result) {
        syslog(LOG_ERR, "Failed to send event: %s", error ? error->message : "Unknown error");
        if (error) g_error_free(error);
        return FALSE;
    }

    syslog(LOG_INFO, "Sent %s event: plate=%s, direction=%s, carID=%d, confidence=%.2f",
           event_type, data->plate, data->direction, data->car_id, data->confidence);

    return TRUE;
}

// Simple wrapper for backward compatibility
static gboolean send_alpv_event(const char *plate, const char *direction,
                                 const char *event_type, double confidence,
                                 const char *vehicle_color, const char *vehicle_type,
                                 int car_id) {
    LPVEventData data = {
        .plate = plate,
        .direction = direction,
        .confidence = confidence,
        .vehicle_color = vehicle_color,
        .vehicle_type = vehicle_type,
        .car_id = car_id,
        .car_state = (strcmp(event_type, "new") == 0) ? "new" : "tracked",
        .country = "SWE",
        .region = "AXIS",
        .width = 120 + (rand() % 60),   // 120-180px
        .height = 30 + (rand() % 20),   // 30-50px
        .consumed_time = 50 + (rand() % 100), // 50-150ms
    };
    return send_alpv_event_full(event_type, &data);
}

// Auto mode thread
static void *auto_mode_thread(void *arg) {
    (void)arg;

    while (app_running) {
        pthread_mutex_lock(&auto_mutex);
        int enabled = auto_mode_enabled;
        int interval = auto_interval_ms;
        pthread_mutex_unlock(&auto_mutex);

        if (enabled) {
            // Get next car ID
            int car_id = __sync_fetch_and_add(&global_car_id, 1);

            // Random plate from pool
            int plate_idx = rand() % NUM_SAMPLE_PLATES;
            char plate[16];
            generate_plate(plate_idx, plate, sizeof(plate));

            // Random direction
            const char *directions[] = {"in", "out", "unknown"};
            int dir_idx = rand() % 3;
            const char *direction = directions[dir_idx];

            // Random event type (30% New, 70% Update)
            const char *event_type = (rand() % 10 < 3) ? "new" : "update";

            // Random confidence 0.85-0.99
            double confidence = 0.85 + (rand() % 15) / 100.0;

            // Random vehicle attributes
            const char *colors[] = {"BLACK", "WHITE", "SILVER", "RED", "BLUE", "GREEN"};
            const char *types[] = {"CAR", "TRUCK", "MOTORCYCLE", "VAN"};
            const char *color = colors[rand() % 6];
            const char *type = types[rand() % 4];

            send_alpv_event(plate, direction, event_type, confidence, color, type, car_id);
        }

        usleep(interval * 1000);
    }

    return NULL;
}

// URL decode helper
static void url_decode(char *dst, const char *src) {
    char a, b;
    while (*src) {
        if ((*src == '%') && ((a = src[1]) && (b = src[2])) &&
            (isxdigit(a) && isxdigit(b))) {
            if (a >= 'a') a -= 'a' - 'A';
            if (a >= 'A') a -= ('A' - 10);
            else a -= '0';
            if (b >= 'a') b -= 'a' - 'A';
            if (b >= 'A') b -= ('A' - 10);
            else b -= '0';
            *dst++ = 16 * a + b;
            src += 3;
        } else if (*src == '+') {
            *dst++ = ' ';
            src++;
        } else {
            *dst++ = *src++;
        }
    }
    *dst++ = '\0';
}

// Parse query parameter
static int get_query_param(const struct mg_request_info *ri, const char *name, char *buf, size_t buf_len) {
    const char *qs = ri->query_string;
    if (!qs) return 0;

    size_t name_len = strlen(name);
    const char *p = qs;

    while (*p) {
        if (strncmp(p, name, name_len) == 0 && p[name_len] == '=') {
            p += name_len + 1;
            const char *end = strchr(p, '&');
            size_t len = end ? (size_t)(end - p) : strlen(p);
            if (len >= buf_len) len = buf_len - 1;

            char encoded[256] = {0};
            strncpy(encoded, p, len < 255 ? len : 255);
            url_decode(buf, encoded);
            return 1;
        }

        const char *next = strchr(p, '&');
        if (!next) break;
        p = next + 1;
    }

    return 0;
}

// Web handler: API send event
static int api_send_handler(struct mg_connection *conn, void *cb_data) {
    (void)cb_data;

    const struct mg_request_info *ri = mg_get_request_info(conn);

    char plate[64] = "";
    char direction[16] = "unknown";
    char event_type[16] = "update";
    char confidence_str[16] = "0.95";
    char color[32] = "UNKNOWN";
    char vtype[32] = "CAR";
    char car_id_str[16] = "0";
    char width_str[16] = "0";
    char height_str[16] = "0";

    get_query_param(ri, "plate", plate, sizeof(plate));
    get_query_param(ri, "direction", direction, sizeof(direction));
    get_query_param(ri, "event_type", event_type, sizeof(event_type));
    get_query_param(ri, "confidence", confidence_str, sizeof(confidence_str));
    get_query_param(ri, "color", color, sizeof(color));
    get_query_param(ri, "vehicle_type", vtype, sizeof(vtype));
    get_query_param(ri, "car_id", car_id_str, sizeof(car_id_str));
    get_query_param(ri, "width", width_str, sizeof(width_str));
    get_query_param(ri, "height", height_str, sizeof(height_str));

    if (strlen(plate) == 0) {
        mg_printf(conn,
                  "HTTP/1.1 400 Bad Request\r\n"
                  "Content-Type: application/json\r\n"
                  "Access-Control-Allow-Origin: *\r\n"
                  "\r\n"
                  "{\"error\": \"plate is required\"}");
        return 1;
    }

    double confidence = atof(confidence_str);
    int car_id = atoi(car_id_str);
    int width = atoi(width_str);
    int height = atoi(height_str);

    // Auto-assign car_id if not provided or 0
    if (car_id == 0) {
        car_id = __sync_fetch_and_add(&global_car_id, 1);
    }

    // Default dimensions if not provided
    if (width == 0) width = 120 + (rand() % 60);
    if (height == 0) height = 30 + (rand() % 20);

    LPVEventData data = {
        .plate = plate,
        .direction = direction,
        .confidence = confidence,
        .vehicle_color = color,
        .vehicle_type = vtype,
        .car_id = car_id,
        .car_state = (strcmp(event_type, "new") == 0) ? "new" : "tracked",
        .country = "SWE",
        .region = "AXIS",
        .width = width,
        .height = height,
        .consumed_time = 50 + (rand() % 100),
    };

    gboolean success = send_alpv_event_full(event_type, &data);

    mg_printf(conn,
              "HTTP/1.1 %s\r\n"
              "Content-Type: application/json\r\n"
              "Access-Control-Allow-Origin: *\r\n"
              "\r\n"
              "{\"success\": %s, \"plate\": \"%s\", \"direction\": \"%s\", \"event_type\": \"%s\", \"car_id\": %d}",
              success ? "200 OK" : "500 Internal Server Error",
              success ? "true" : "false",
              plate, direction, event_type, car_id);

    return 1;
}

// Web handler: API sequence mode - simulates realistic plate detection
// Sends: New (partial/low conf) -> Update (refined) -> Update (final with direction)
static int api_sequence_handler(struct mg_connection *conn, void *cb_data) {
    (void)cb_data;

    const struct mg_request_info *ri = mg_get_request_info(conn);

    char plate[64] = "";
    char direction[16] = "in";
    char color[32] = "WHITE";
    char vtype[32] = "CAR";
    char delay_str[16] = "500";
    char char_change_str[8] = "false";

    get_query_param(ri, "plate", plate, sizeof(plate));
    get_query_param(ri, "direction", direction, sizeof(direction));
    get_query_param(ri, "color", color, sizeof(color));
    get_query_param(ri, "vehicle_type", vtype, sizeof(vtype));
    get_query_param(ri, "delay", delay_str, sizeof(delay_str));
    get_query_param(ri, "char_change", char_change_str, sizeof(char_change_str));

    if (strlen(plate) == 0) {
        mg_printf(conn,
                  "HTTP/1.1 400 Bad Request\r\n"
                  "Content-Type: application/json\r\n"
                  "Access-Control-Allow-Origin: *\r\n"
                  "\r\n"
                  "{\"error\": \"plate is required\"}");
        return 1;
    }

    int delay_ms = atoi(delay_str);
    if (delay_ms < 100) delay_ms = 100;
    if (delay_ms > 5000) delay_ms = 5000;

    int do_char_change = (strcmp(char_change_str, "true") == 0 || strcmp(char_change_str, "1") == 0);

    // Get a car_id for this sequence
    int car_id = __sync_fetch_and_add(&global_car_id, 1);

    // Prepare plates for sequence
    char plate1[64], plate2[64], plate3[64];
    size_t plen = strlen(plate);

    // Step 1: New event - partial plate (truncated or with ? chars)
    if (plen > 3) {
        snprintf(plate1, sizeof(plate1), "%.*s???", (int)(plen - 3), plate);
    } else {
        snprintf(plate1, sizeof(plate1), "???");
    }

    // Step 2: Update - better but maybe one char wrong
    if (do_char_change && plen > 2) {
        strncpy(plate2, plate, sizeof(plate2) - 1);
        plate2[sizeof(plate2) - 1] = '\0';
        // Change one character (e.g., O -> 0 or I -> 1)
        for (size_t i = 0; i < plen; i++) {
            if (plate2[i] == 'O') { plate2[i] = '0'; break; }
            if (plate2[i] == '0') { plate2[i] = 'O'; break; }
            if (plate2[i] == 'I') { plate2[i] = '1'; break; }
            if (plate2[i] == '1') { plate2[i] = 'I'; break; }
            if (plate2[i] == 'B') { plate2[i] = '8'; break; }
            if (plate2[i] == '8') { plate2[i] = 'B'; break; }
        }
    } else {
        strncpy(plate2, plate, sizeof(plate2) - 1);
        plate2[sizeof(plate2) - 1] = '\0';
    }

    // Step 3: Final plate
    strncpy(plate3, plate, sizeof(plate3) - 1);
    plate3[sizeof(plate3) - 1] = '\0';

    syslog(LOG_INFO, "Starting sequence: %s -> %s -> %s (carID=%d, delay=%dms)",
           plate1, plate2, plate3, car_id, delay_ms);

    // Event 1: ALPV.New - initial detection, low confidence, no direction
    LPVEventData data1 = {
        .plate = plate1,
        .direction = "unknown",
        .confidence = 0.65 + (rand() % 10) / 100.0,  // 0.65-0.75
        .vehicle_color = color,
        .vehicle_type = vtype,
        .car_id = car_id,
        .car_state = "new",
        .country = "SWE",
        .region = "AXIS",
        .width = 80 + (rand() % 30),   // smaller initially
        .height = 20 + (rand() % 10),
        .consumed_time = 30 + (rand() % 50),
    };
    gboolean s1 = send_alpv_event_full("new", &data1);

    usleep(delay_ms * 1000);

    // Event 2: ALPV.Update - refined, better confidence, still unknown direction
    LPVEventData data2 = {
        .plate = plate2,
        .direction = "unknown",
        .confidence = 0.80 + (rand() % 10) / 100.0,  // 0.80-0.90
        .vehicle_color = color,
        .vehicle_type = vtype,
        .car_id = car_id,
        .car_state = "tracked",
        .country = "SWE",
        .region = "AXIS",
        .width = 100 + (rand() % 40),
        .height = 25 + (rand() % 15),
        .consumed_time = 40 + (rand() % 60),
    };
    gboolean s2 = send_alpv_event_full("update", &data2);

    usleep(delay_ms * 1000);

    // Event 3: ALPV.Update - final, high confidence, with direction
    LPVEventData data3 = {
        .plate = plate3,
        .direction = direction,
        .confidence = 0.92 + (rand() % 8) / 100.0,  // 0.92-0.99
        .vehicle_color = color,
        .vehicle_type = vtype,
        .car_id = car_id,
        .car_state = "tracked",
        .country = "SWE",
        .region = "AXIS",
        .width = 120 + (rand() % 60),
        .height = 30 + (rand() % 20),
        .consumed_time = 50 + (rand() % 100),
    };
    gboolean s3 = send_alpv_event_full("update", &data3);

    mg_printf(conn,
              "HTTP/1.1 200 OK\r\n"
              "Content-Type: application/json\r\n"
              "Access-Control-Allow-Origin: *\r\n"
              "\r\n"
              "{"
              "\"success\": true, "
              "\"car_id\": %d, "
              "\"sequence\": ["
              "{\"type\": \"new\", \"plate\": \"%s\", \"confidence\": %.2f, \"success\": %s},"
              "{\"type\": \"update\", \"plate\": \"%s\", \"confidence\": %.2f, \"success\": %s},"
              "{\"type\": \"update\", \"plate\": \"%s\", \"confidence\": %.2f, \"direction\": \"%s\", \"success\": %s}"
              "]"
              "}",
              car_id,
              plate1, data1.confidence, s1 ? "true" : "false",
              plate2, data2.confidence, s2 ? "true" : "false",
              plate3, data3.confidence, direction, s3 ? "true" : "false");

    return 1;
}

// Web handler: API auto mode control
static int api_auto_handler(struct mg_connection *conn, void *cb_data) {
    (void)cb_data;

    const struct mg_request_info *ri = mg_get_request_info(conn);

    char enabled_str[8] = "";
    char interval_str[16] = "";

    get_query_param(ri, "enabled", enabled_str, sizeof(enabled_str));
    get_query_param(ri, "interval", interval_str, sizeof(interval_str));

    pthread_mutex_lock(&auto_mutex);

    if (strlen(enabled_str) > 0) {
        auto_mode_enabled = (strcmp(enabled_str, "true") == 0 || strcmp(enabled_str, "1") == 0);
        syslog(LOG_INFO, "Auto mode %s", auto_mode_enabled ? "enabled" : "disabled");
    }

    if (strlen(interval_str) > 0) {
        int interval = atoi(interval_str);
        if (interval >= 500 && interval <= 60000) {
            auto_interval_ms = interval;
            syslog(LOG_INFO, "Auto interval set to %d ms", auto_interval_ms);
        }
    }

    int enabled = auto_mode_enabled;
    int interval = auto_interval_ms;

    pthread_mutex_unlock(&auto_mutex);

    mg_printf(conn,
              "HTTP/1.1 200 OK\r\n"
              "Content-Type: application/json\r\n"
              "Access-Control-Allow-Origin: *\r\n"
              "\r\n"
              "{\"enabled\": %s, \"interval_ms\": %d}",
              enabled ? "true" : "false",
              interval);

    return 1;
}

// Web handler: API status
static int api_status_handler(struct mg_connection *conn, void *cb_data) {
    (void)cb_data;

    pthread_mutex_lock(&auto_mutex);
    int enabled = auto_mode_enabled;
    int interval = auto_interval_ms;
    pthread_mutex_unlock(&auto_mutex);

    // Build plates JSON array (show first 20 as examples)
    char plates_json[2048] = "[";
    int show_count = 20;
    for (int i = 0; i < show_count; i++) {
        char plate[16];
        generate_plate(i * (NUM_SAMPLE_PLATES / show_count), plate, sizeof(plate));
        char buf[64];
        snprintf(buf, sizeof(buf), "%s\"%s\"", i > 0 ? "," : "", plate);
        strcat(plates_json, buf);
    }
    strcat(plates_json, "]");

    mg_printf(conn,
              "HTTP/1.1 200 OK\r\n"
              "Content-Type: application/json\r\n"
              "Access-Control-Allow-Origin: *\r\n"
              "\r\n"
              "{"
              "\"new_event_id\": %u, "
              "\"update_event_id\": %u, "
              "\"auto_mode\": %s, "
              "\"auto_interval_ms\": %d, "
              "\"next_car_id\": %d, "
              "\"sample_plates\": %s"
              "}",
              new_event_id,
              update_event_id,
              enabled ? "true" : "false",
              interval,
              global_car_id,
              plates_json);

    return 1;
}

// Web handler: Serve index.html
static int root_handler(struct mg_connection *conn, void *cb_data) {
    (void)cb_data;
    mg_send_file(conn, "html/index.html");
    return 1;
}

// Initialize web server
static gboolean init_web_server(void) {
    mg_init_library(0);

    struct mg_callbacks callbacks = {0};
    const char *options[] = {
        "listening_ports", WEB_PORT,
        "request_timeout_ms", "10000",
        "num_threads", "4",
        NULL
    };

    web_ctx = mg_start(&callbacks, NULL, options);
    if (!web_ctx) {
        syslog(LOG_ERR, "Failed to start web server");
        return FALSE;
    }

    mg_set_request_handler(web_ctx, "/", root_handler, NULL);
    mg_set_request_handler(web_ctx, "/api/send", api_send_handler, NULL);
    mg_set_request_handler(web_ctx, "/api/sequence", api_sequence_handler, NULL);
    mg_set_request_handler(web_ctx, "/api/auto", api_auto_handler, NULL);
    mg_set_request_handler(web_ctx, "/api/status", api_status_handler, NULL);

    syslog(LOG_INFO, "Web server started on port %s", WEB_PORT);

    return TRUE;
}

// Main
int main(void) {
    openlog("lpv_simulator", LOG_PID | LOG_CONS, LOG_USER);
    syslog(LOG_INFO, "LPV Simulator starting...");

    // Seed random
    srand(time(NULL));

    // Signal handlers
    signal(SIGTERM, signal_handler);
    signal(SIGINT, signal_handler);

    // Initialize event handler
    event_handler = ax_event_handler_new();
    if (!event_handler) {
        syslog(LOG_ERR, "Failed to create event handler");
        return 1;
    }

    // Declare events
    if (!declare_new_event()) {
        syslog(LOG_ERR, "Failed to declare New event");
        return 1;
    }

    if (!declare_update_event()) {
        syslog(LOG_ERR, "Failed to declare Update event");
        return 1;
    }

    // Initialize web server
    if (!init_web_server()) {
        syslog(LOG_ERR, "Failed to initialize web server");
        return 1;
    }

    // Start auto mode thread
    pthread_create(&auto_thread, NULL, auto_mode_thread, NULL);

    // Run main loop
    main_loop = g_main_loop_new(NULL, FALSE);
    syslog(LOG_INFO, "LPV Simulator running. Web UI at http://localhost:%s", WEB_PORT);
    g_main_loop_run(main_loop);

    // Cleanup
    syslog(LOG_INFO, "LPV Simulator shutting down...");

    pthread_mutex_lock(&auto_mutex);
    auto_mode_enabled = 0;
    pthread_mutex_unlock(&auto_mutex);
    pthread_join(auto_thread, NULL);

    if (web_ctx) {
        mg_stop(web_ctx);
        mg_exit_library();
    }

    if (event_handler) {
        ax_event_handler_free(event_handler);
    }

    if (main_loop) {
        g_main_loop_unref(main_loop);
    }

    closelog();
    return 0;
}
