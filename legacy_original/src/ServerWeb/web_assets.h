#pragma once
// Déclarations extern des ressources web (gzip-compressées pour HTML/CSS/JS)
#include <Arduino.h>

// Utilisation de la PSRAM pour les assets web (libère la SRAM)
#ifdef BOARD_HAS_PSRAM
  #define WEB_STORAGE_ATTR
#else
  #define WEB_STORAGE_ATTR PROGMEM
#endif

class AsyncWebServer;
void AddRoutesToServer(AsyncWebServer& server, const char* PortailPage, const char* DefaultPage);

namespace WEB {
  extern const uint8_t Dashboard_html[] WEB_STORAGE_ATTR;
  extern const size_t Dashboard_html_len;
  extern const uint8_t dashboard_js[] WEB_STORAGE_ATTR;
  extern const size_t dashboard_js_len;
  extern const uint8_t Game_ConfigPersoGame_html[] WEB_STORAGE_ATTR;
  extern const size_t Game_ConfigPersoGame_html_len;
  extern const uint8_t Game_ConfigPersoGame_js[] WEB_STORAGE_ATTR;
  extern const size_t Game_ConfigPersoGame_js_len;
  extern const uint8_t Game_disciplines_html[] WEB_STORAGE_ATTR;
  extern const size_t Game_disciplines_html_len;
  extern const uint8_t Game_disciplines_js[] WEB_STORAGE_ATTR;
  extern const size_t Game_disciplines_js_len;
  extern const uint8_t Game_Game_html[] WEB_STORAGE_ATTR;
  extern const size_t Game_Game_html_len;
  extern const uint8_t Game_Game_js[] WEB_STORAGE_ATTR;
  extern const size_t Game_Game_js_len;
  extern const uint8_t Game_GameEngine_js[] WEB_STORAGE_ATTR;
  extern const size_t Game_GameEngine_js_len;
  extern const uint8_t index_html[] WEB_STORAGE_ATTR;
  extern const size_t index_html_len;
  extern const uint8_t Option_html[] WEB_STORAGE_ATTR;
  extern const size_t Option_html_len;
  extern const uint8_t Option_js[] WEB_STORAGE_ATTR;
  extern const size_t Option_js_len;
  extern const uint8_t Utils_app_logo_js[] WEB_STORAGE_ATTR;
  extern const size_t Utils_app_logo_js_len;
  extern const uint8_t Utils_favicon_ico[] WEB_STORAGE_ATTR;
  extern const size_t Utils_favicon_ico_len;
  extern const uint8_t Utils_InitNoSleep_js[] WEB_STORAGE_ATTR;
  extern const size_t Utils_InitNoSleep_js_len;
  extern const uint8_t Utils_LogoPrestatir_png[] WEB_STORAGE_ATTR;
  extern const size_t Utils_LogoPrestatir_png_len;
  extern const uint8_t Utils_neon_bg_js[] WEB_STORAGE_ATTR;
  extern const size_t Utils_neon_bg_js_len;
  extern const uint8_t Utils_NoSleep_js[] WEB_STORAGE_ATTR;
  extern const size_t Utils_NoSleep_js_len;
  extern const uint8_t Utils_Portail_html[] WEB_STORAGE_ATTR;
  extern const size_t Utils_Portail_html_len;
  extern const uint8_t Utils_Portail_js[] WEB_STORAGE_ATTR;
  extern const size_t Utils_Portail_js_len;
  extern const uint8_t Utils_style_css[] WEB_STORAGE_ATTR;
  extern const size_t Utils_style_css_len;
  extern const uint8_t Utils_theme_js[] WEB_STORAGE_ATTR;
  extern const size_t Utils_theme_js_len;
  extern const uint8_t Utils_WebSocketAPI_js[] WEB_STORAGE_ATTR;
  extern const size_t Utils_WebSocketAPI_js_len;
  extern const uint8_t Wifi_html[] WEB_STORAGE_ATTR;
  extern const size_t Wifi_html_len;
  extern const uint8_t Wifi_js[] WEB_STORAGE_ATTR;
  extern const size_t Wifi_js_len;
} // namespace WEB
