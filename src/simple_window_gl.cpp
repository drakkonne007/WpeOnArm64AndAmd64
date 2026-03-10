/*
 * УПРОЩЁННЫЙ пример WPE WebKit рендеринга в Wayland окно
 * ИСПОЛЬЗУЕТ EGLImage (GPU zero-copy) - самый быстрый вариант для Raspberry Pi
 */

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <fstream>
#include <sstream>

#include <wayland-client.h>
#include <wayland-server.h>
#include <wayland-egl.h>
#include <epoxy/egl.h>
#include <epoxy/gl.h>

#include <wpe/webkit.h>
#include <wpe/fdo.h>
#include <wpe/fdo-egl.h>
#include <glib.h>

#include "xdg-shell-client-protocol.h"

// Глобальные переменные
struct {
    struct wl_display* display = nullptr;
    struct wl_compositor* compositor = nullptr;
    struct xdg_wm_base* xdg_wm = nullptr;
    struct wl_surface* surface = nullptr;
    struct xdg_surface* xdg_surface = nullptr;
    struct xdg_toplevel* xdg_toplevel = nullptr;
    struct wl_egl_window* egl_window = nullptr;
    
    EGLDisplay egl_display = EGL_NO_DISPLAY;
    EGLContext egl_context = EGL_NO_CONTEXT;
    EGLSurface egl_surface = EGL_NO_SURFACE;
    EGLConfig egl_config;
    
    GLuint program = 0;
    GLuint texture = 0;
    
    uint32_t width = 1024;
    uint32_t height = 768;
    
    GMainLoop* loop = nullptr;
    GSource* wl_source = nullptr;
    
    struct wpe_view_backend_exportable_fdo* exportable = nullptr;
    int frame_count = 0;
} g;

// Wayland listeners
static const struct xdg_wm_base_listener xdg_wm_listener = {
    .ping = [](void*, struct xdg_wm_base* xdg, uint32_t serial) {
        xdg_wm_base_pong(xdg, serial);
    }
};

static const struct xdg_surface_listener xdg_surface_listener = {
    .configure = [](void*, struct xdg_surface* xdg_surface, uint32_t serial) {
        xdg_surface_ack_configure(xdg_surface, serial);
    }
};

static const struct xdg_toplevel_listener xdg_toplevel_listener = {
    .configure = [](void*, struct xdg_toplevel*, int32_t width, int32_t height, struct wl_array*) {
        if (width > 0 && height > 0) {
            g.width = width;
            g.height = height;
            if (g.egl_window)
                wl_egl_window_resize(g.egl_window, width, height, 0, 0);
        }
    },
    .close = [](void*, struct xdg_toplevel*) {
        g_main_loop_quit(g.loop);
    }
};

static const struct wl_registry_listener registry_listener = {
    .global = [](void*, struct wl_registry* registry, uint32_t name, const char* interface, uint32_t) {
        if (!strcmp(interface, wl_compositor_interface.name))
            g.compositor = (struct wl_compositor*)wl_registry_bind(registry, name, &wl_compositor_interface, 1);
        else if (!strcmp(interface, xdg_wm_base_interface.name)) {
            g.xdg_wm = (struct xdg_wm_base*)wl_registry_bind(registry, name, &xdg_wm_base_interface, 1);
            xdg_wm_base_add_listener(g.xdg_wm, &xdg_wm_listener, nullptr);
        }
    },
    .global_remove = [](void*, struct wl_registry*, uint32_t) {}
};

// Wayland event source (из рабочего примера)
struct WaylandSource {
    GSource source;
    GPollFD pfd;
};

static GSourceFuncs wayland_source_funcs = {
    .prepare = [](GSource* base, gint* timeout) -> gboolean {
        *timeout = -1;
        wl_display_dispatch_pending(g.display);
        wl_display_flush(g.display);
        return FALSE;
    },
    .check = [](GSource* base) -> gboolean {
        auto* source = (WaylandSource*)base;
        return !!source->pfd.revents;
    },
    .dispatch = [](GSource* base, GSourceFunc, gpointer) -> gboolean {
        auto* source = (WaylandSource*)base;
        if (source->pfd.revents & G_IO_IN)
            wl_display_dispatch(g.display);
        source->pfd.revents = 0;
        return TRUE;
    },
    .finalize = nullptr
};

// OpenGL shaders
static const char* vertex_shader = R"(
attribute vec2 position;
attribute vec2 texcoord;
varying vec2 v_texcoord;
void main() {
    gl_Position = vec4(position, 0.0, 1.0);
    v_texcoord = texcoord;
}
)";

static const char* fragment_shader = R"(
precision mediump float;
varying vec2 v_texcoord;
uniform sampler2D texture;
void main() {
    gl_FragColor = texture2D(texture, v_texcoord);
}
)";

bool init_egl() {
    g.egl_display = eglGetDisplay((EGLNativeDisplayType)g.display);
    if (!eglInitialize(g.egl_display, nullptr, nullptr)) return false;
    eglBindAPI(EGL_OPENGL_ES_API);
    
    EGLint config_attribs[] = {
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_NONE
    };
    EGLint num_configs;
    eglChooseConfig(g.egl_display, config_attribs, &g.egl_config, 1, &num_configs);
    EGLint context_attribs[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    g.egl_context = eglCreateContext(g.egl_display, g.egl_config, EGL_NO_CONTEXT, context_attribs);
    return g.egl_context != EGL_NO_CONTEXT;
}

GLuint compile_shader(GLenum type, const char* source) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    return shader;
}

bool init_gl() {
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vertex_shader);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fragment_shader);
    g.program = glCreateProgram();
    glAttachShader(g.program, vs);
    glAttachShader(g.program, fs);
    glLinkProgram(g.program);
    glUseProgram(g.program);
    
    float vertices[] = {
        -1.0f, -1.0f,  0.0f, 1.0f,
         1.0f, -1.0f,  1.0f, 1.0f,
        -1.0f,  1.0f,  0.0f, 0.0f,
         1.0f,  1.0f,  1.0f, 0.0f
    };
    GLuint vbo;
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    
    GLint pos_loc = glGetAttribLocation(g.program, "position");
    GLint tex_loc = glGetAttribLocation(g.program, "texcoord");
    glEnableVertexAttribArray(pos_loc);
    glVertexAttribPointer(pos_loc, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(tex_loc);
    glVertexAttribPointer(tex_loc, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    return true;
}

void render_frame() {
    eglMakeCurrent(g.egl_display, g.egl_surface, g.egl_surface, g.egl_context);
    glClearColor(0.2f, 0.3f, 0.4f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (g.texture) {
        glUseProgram(g.program);
        glBindTexture(GL_TEXTURE_2D, g.texture);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    eglSwapBuffers(g.egl_display, g.egl_surface);
}

// Callback (Zero-Copy)
void on_export_fdo_egl_image(void* data, struct wpe_fdo_egl_exported_image* image) {
    // printf("Export FDO EGL Image callback!\n");
    
    // Release previous image if needed
    static struct wpe_fdo_egl_exported_image* last_image = nullptr;
    if (last_image) {
        wpe_view_backend_exportable_fdo_egl_dispatch_release_exported_image(g.exportable, last_image);
    }
    last_image = image;

    if (!g.texture) {
        glGenTextures(1, &g.texture);
        glBindTexture(GL_TEXTURE_2D, g.texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
    glBindTexture(GL_TEXTURE_2D, g.texture);
    
    EGLImageKHR egl_image = wpe_fdo_egl_exported_image_get_egl_image(image);
    glEGLImageTargetTexture2DOES(GL_TEXTURE_2D, (GLeglImageOES)egl_image);
    
    render_frame();
    
    wpe_view_backend_exportable_fdo_dispatch_frame_complete(g.exportable);
}

// Callback (SHM Fallback - improved from player-c)
void on_export_shm_buffer(void* data, struct wpe_fdo_shm_exported_buffer* buffer) {
    // printf("SHM Fallback triggered (WSL / No GPU)\n");
    
    auto* shm_buffer = wpe_fdo_shm_exported_buffer_get_shm_buffer(buffer);
    int width = wl_shm_buffer_get_width(shm_buffer);
    int height = wl_shm_buffer_get_height(shm_buffer);
    int stride = wl_shm_buffer_get_stride(shm_buffer);
    void* shm_data = wl_shm_buffer_get_data(shm_buffer);

    if (!g.texture) {
        glGenTextures(1, &g.texture);
    }
    glBindTexture(GL_TEXTURE_2D, g.texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Use GL_UNPACK_ROW_LENGTH to handle stride correctly
    glPixelStorei(GL_UNPACK_ROW_LENGTH, stride / 4);
    
    // Note: WPE SHM usually uses BGRA
#ifndef GL_BGRA_EXT
#define GL_BGRA_EXT 0x80E1
#endif
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_BGRA_EXT, GL_UNSIGNED_BYTE, shm_data);
    
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);

    render_frame();

    wpe_view_backend_exportable_fdo_dispatch_release_shm_exported_buffer(g.exportable, buffer);
    wpe_view_backend_exportable_fdo_dispatch_frame_complete(g.exportable);
}

// Helper to read file
std::string read_file(const char* path) {
    if (!path) return "";
    std::ifstream t(path);
    if (!t.good()) return "";
    std::stringstream buffer;
    buffer << t.rdbuf();
    return buffer.str();
}

int main(int argc, char** argv) {
    // Parse arguments: <width> <height> <html_file>
    if (argc >= 3) {
        g.width = atoi(argv[1]);
        g.height = atoi(argv[2]);
    }
    const char* html_path = (argc >= 4) ? argv[3] : "index.html";

    printf("Starting WPE Simple GL Example (Size: %dx%d, Content: %s)...\n", g.width, g.height, html_path);
    
    g.display = wl_display_connect(nullptr);
    if (!g.display) {
        printf("FAILED to connect to Wayland display. Is WESTON/WAYLAND_DISPLAY set?\n");
        return 1;
    }

    auto* registry = wl_display_get_registry(g.display);
    wl_registry_add_listener(registry, &registry_listener, nullptr);
    wl_display_roundtrip(g.display);
    
    g.surface = wl_compositor_create_surface(g.compositor);
    g.xdg_surface = xdg_wm_base_get_xdg_surface(g.xdg_wm, g.surface);
    xdg_surface_add_listener(g.xdg_surface, &xdg_surface_listener, nullptr);
    g.xdg_toplevel = xdg_surface_get_toplevel(g.xdg_surface);
    xdg_toplevel_add_listener(g.xdg_toplevel, &xdg_toplevel_listener, nullptr);
    wl_surface_commit(g.surface);
    wl_display_roundtrip(g.display);
    
    if (!init_egl()) {
         printf("Failed to init EGL\n");
         return 1;
    }
    g.egl_window = wl_egl_window_create(g.surface, g.width, g.height);
    g.egl_surface = eglCreateWindowSurface(g.egl_display, g.egl_config, (EGLNativeWindowType)g.egl_window, nullptr);
    
    eglMakeCurrent(g.egl_display, g.egl_surface, g.egl_surface, g.egl_context);
    init_gl();

    wpe_fdo_initialize_for_egl_display(g.egl_display);
    
    static struct wpe_view_backend_exportable_fdo_egl_client exportable_client = {
        .export_egl_image = nullptr,
        .export_fdo_egl_image = on_export_fdo_egl_image,
        .export_shm_buffer = on_export_shm_buffer,
    };
    
    g.exportable = wpe_view_backend_exportable_fdo_egl_create(&exportable_client, nullptr, g.width, g.height);
    auto* wpe_backend = wpe_view_backend_exportable_fdo_get_view_backend(g.exportable);
    wpe_view_backend_add_activity_state(wpe_backend, wpe_view_activity_state_visible | wpe_view_activity_state_focused | wpe_view_activity_state_in_window);
    
    auto* webkit_backend = webkit_web_view_backend_new(wpe_backend, nullptr, nullptr);
    auto* webview = WEBKIT_WEB_VIEW(webkit_web_view_new(webkit_backend));
    
    // Transparency (from production)
    WebKitColor transparent = { 0.0, 0.0, 0.0, 0.0 };
    webkit_web_view_set_background_color(webview, &transparent);

    auto* settings = webkit_web_view_get_settings(webview);
    webkit_settings_set_enable_write_console_messages_to_stdout(settings, TRUE);
    webkit_settings_set_enable_developer_extras(settings, TRUE);
    webkit_settings_set_allow_universal_access_from_file_urls(settings, TRUE);
    webkit_settings_set_allow_file_access_from_file_urls(settings, TRUE);

    // Memory Pressure (from production)
    WebKitMemoryPressureSettings* memSettings = webkit_memory_pressure_settings_new();
    webkit_memory_pressure_settings_set_strict_threshold(memSettings, 0.9);
    webkit_memory_pressure_settings_set_conservative_threshold(memSettings, 0.7); 
    webkit_network_session_set_memory_pressure_settings(memSettings);
    webkit_memory_pressure_settings_free(memSettings);

    std::string html_content = read_file(html_path);
    if (html_content.empty()) {
        printf("DEBUG: Failed to read %s, using fallback content\n", html_path);
        html_content = "<html><body style='background:transparent; color:white;'><h1>WPE RPi5 Example</h1><p>Fallback content loaded! (Check index.html path)</p></body></html>";
    }
    
    char* cwd = get_current_dir_name();
    std::string base_path = std::string(cwd) + "/";
    free(cwd);
    char* base_uri = g_filename_to_uri(base_path.c_str(), nullptr, nullptr);

    webkit_web_view_load_html(webview, html_content.c_str(), base_uri);
    g_free(base_uri);
    
    g.wl_source = g_source_new(&wayland_source_funcs, sizeof(WaylandSource));
    auto* wl_src = (WaylandSource*)g.wl_source;
    wl_src->pfd.fd = wl_display_get_fd(g.display);
    wl_src->pfd.events = G_IO_IN | G_IO_ERR | G_IO_HUP;
    g_source_add_poll(g.wl_source, &wl_src->pfd);
    g_source_attach(g.wl_source, g_main_context_get_thread_default());
    
    printf("Entering main loop...\n");
    g.loop = g_main_loop_new(nullptr, FALSE);
    g_main_loop_run(g.loop);
    
    return 0;
}
