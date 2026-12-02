#pragma once

// Codes couleur ANSI pour le terminal série
#define ANSI_COLOR_RESET   "\033[0m"
#define ANSI_COLOR_RED     "\033[31m"
#define ANSI_COLOR_GREEN   "\033[32m"
#define ANSI_COLOR_YELLOW  "\033[33m"
#define ANSI_COLOR_BLUE    "\033[34m"
#define ANSI_COLOR_MAGENTA "\033[35m"
#define ANSI_COLOR_CYAN    "\033[36m"
#define ANSI_COLOR_WHITE   "\033[37m"
#define ANSI_COLOR_BRIGHT_RED     "\033[91m"
#define ANSI_COLOR_BRIGHT_GREEN   "\033[92m"
#define ANSI_COLOR_BRIGHT_YELLOW  "\033[93m"
#define ANSI_COLOR_BRIGHT_BLUE    "\033[94m"
#define ANSI_COLOR_BRIGHT_MAGENTA "\033[95m"
#define ANSI_COLOR_BRIGHT_CYAN    "\033[96m"

// Macros de debug conditionnelles pour chaque module

#if DEBUG_DISCOVERY>0
  #define DEBUG_DISCOVERY_PRINT(x) Serial.print(ANSI_COLOR_MAGENTA); Serial.print(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_DISCOVERY_PRINTLN(x) Serial.print(ANSI_COLOR_MAGENTA); Serial.println(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_DISCOVERY_PRINTF(...) Serial.print(ANSI_COLOR_MAGENTA); Serial.printf(__VA_ARGS__); Serial.print(ANSI_COLOR_RESET)
#else
  #define DEBUG_DISCOVERY_PRINT(x)
  #define DEBUG_DISCOVERY_PRINTLN(x)
  #define DEBUG_DISCOVERY_PRINTF(...)
#endif

#if DEBUG_GAMEENGINE>0
  #define DEBUG_GAMEENGINE_PRINT(x) Serial.print(ANSI_COLOR_GREEN); Serial.print(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_GAMEENGINE_PRINTLN(x) Serial.print(ANSI_COLOR_GREEN); Serial.println(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_GAMEENGINE_PRINTF(...) Serial.print(ANSI_COLOR_GREEN); Serial.printf(__VA_ARGS__); Serial.print(ANSI_COLOR_RESET)
#else
  #define DEBUG_GAMEENGINE_PRINT(x)
  #define DEBUG_GAMEENGINE_PRINTLN(x)
  #define DEBUG_GAMEENGINE_PRINTF(...)
#endif

#if DEBUG_HARDWARECONTROLLER>0
  #define DEBUG_HW_PRINT(x) Serial.print(ANSI_COLOR_BRIGHT_GREEN); Serial.print(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_HW_PRINTLN(x) Serial.print(ANSI_COLOR_BRIGHT_GREEN); Serial.println(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_HW_PRINTF(...) Serial.print(ANSI_COLOR_BRIGHT_GREEN); Serial.printf(__VA_ARGS__); Serial.print(ANSI_COLOR_RESET)
#else
  #define DEBUG_HW_PRINT(x)
  #define DEBUG_HW_PRINTLN(x)
  #define DEBUG_HW_PRINTF(...)
#endif

#if DEBUG_SERVERWEB>0
  #define DEBUG_WEB_PRINT(x) Serial.print(ANSI_COLOR_BLUE); Serial.print(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_WEB_PRINTLN(x) Serial.print(ANSI_COLOR_BLUE); Serial.println(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_WEB_PRINTF(...) Serial.print(ANSI_COLOR_BLUE); Serial.printf(__VA_ARGS__); Serial.print(ANSI_COLOR_RESET)
#else
  #define DEBUG_WEB_PRINT(x)
  #define DEBUG_WEB_PRINTLN(x)
  #define DEBUG_WEB_PRINTF(...)
#endif

#if DEBUG_CENTRALISATEUR>0
  #define DEBUG_CENTRAL_PRINT(x) Serial.print(ANSI_COLOR_CYAN); Serial.print(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_CENTRAL_PRINTLN(x) Serial.print(ANSI_COLOR_CYAN); Serial.println(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_CENTRAL_PRINTF(...) Serial.print(ANSI_COLOR_CYAN); Serial.printf(__VA_ARGS__); Serial.print(ANSI_COLOR_RESET)
#else
  #define DEBUG_CENTRAL_PRINT(x)
  #define DEBUG_CENTRAL_PRINTLN(x)
  #define DEBUG_CENTRAL_PRINTF(...)
#endif

#if DEBUG_COMMANDPROCESSOR>0
  #define DEBUG_CMD_PRINT(x) Serial.print(ANSI_COLOR_YELLOW); Serial.print(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_CMD_PRINTLN(x) Serial.print(ANSI_COLOR_YELLOW); Serial.println(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_CMD_PRINTF(...) Serial.print(ANSI_COLOR_YELLOW); Serial.printf(__VA_ARGS__); Serial.print(ANSI_COLOR_RESET)
#else
  #define DEBUG_CMD_PRINT(x)
  #define DEBUG_CMD_PRINTLN(x)
  #define DEBUG_CMD_PRINTF(...)
#endif

#if DEBUG_WIFIMANAGER>0
  #define DEBUG_WIFI_PRINT(x) Serial.print(ANSI_COLOR_BRIGHT_BLUE); Serial.print(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_WIFI_PRINTLN(x) Serial.print(ANSI_COLOR_BRIGHT_BLUE); Serial.println(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_WIFI_PRINTF(...) Serial.print(ANSI_COLOR_BRIGHT_BLUE); Serial.printf(__VA_ARGS__); Serial.print(ANSI_COLOR_RESET)
#else
  #define DEBUG_WIFI_PRINT(x)
  #define DEBUG_WIFI_PRINTLN(x)
  #define DEBUG_WIFI_PRINTF(...)
#endif

#if DEBUG_HTTPWEBSOCKET>0
  #define DEBUG_HTTP_PRINT(x) Serial.print(ANSI_COLOR_BRIGHT_CYAN); Serial.print(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_HTTP_PRINTLN(x) Serial.print(ANSI_COLOR_BRIGHT_CYAN); Serial.println(x); Serial.print(ANSI_COLOR_RESET)
  #define DEBUG_HTTP_PRINTF(...) Serial.print(ANSI_COLOR_BRIGHT_CYAN); Serial.printf(__VA_ARGS__); Serial.print(ANSI_COLOR_RESET)
#else
  #define DEBUG_HTTP_PRINT(x)
  #define DEBUG_HTTP_PRINTLN(x)
  #define DEBUG_HTTP_PRINTF(...)
#endif

// Debug pour le fichier main.cpp (toujours actif)
#define DEBUG_MAIN_PRINT(x) Serial.print(ANSI_COLOR_WHITE); Serial.print(x); Serial.print(ANSI_COLOR_RESET)
#define DEBUG_MAIN_PRINTLN(x) Serial.print(ANSI_COLOR_WHITE); Serial.println(x); Serial.print(ANSI_COLOR_RESET)
#define DEBUG_MAIN_PRINTF(...) Serial.print(ANSI_COLOR_WHITE); Serial.printf(__VA_ARGS__); Serial.print(ANSI_COLOR_RESET)
