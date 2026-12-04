#pragma once

#include <stddef.h>
#include <stdint.h>

namespace prestatir {

constexpr size_t maxDeviceNameCharacters = 20;
constexpr size_t maxDeviceNameBytes = 60;
constexpr uint8_t minBrightnessPercent = 10;
constexpr uint8_t maxBrightnessPercent = 100;
// Le nom est diffusé en morceaux dans les annonces : 10 octets utiles par annonce.
constexpr size_t nameChunkBytes = 10;
constexpr size_t maxNameChunks = maxDeviceNameBytes / nameChunkBytes;

struct DeviceSettings {
    char name[maxDeviceNameBytes + 1]{};
    uint8_t redPercent = maxBrightnessPercent;
    uint8_t greenPercent = maxBrightnessPercent;
};

bool validBrightnessPercent(uint32_t percent);
// Texte UTF-8 de 1 à 20 caractères, sans caractère de contrôle ; une chaîne vide est refusée.
bool validDeviceName(const char* name);
// Applique un pourcentage à un niveau PWM ; un niveau non nul ne s'éteint jamais complètement.
uint8_t scaleLevel(uint8_t level, uint8_t percent);
// Empreinte 8 bits du nom, pour distinguer deux versions d'un nom pendant son réassemblage.
uint8_t deviceNameChecksum(const char* name);

} // namespace prestatir
