#ifndef DISCIPLINES_H
#define DISCIPLINES_H

#include <Arduino.h>

/**
 * Structure représentant une discipline de tir
 */
struct Discipline {
    const char* name;       // Nom de la discipline
    uint32_t tempsRouge;    // Temps phase rouge en ms
    uint32_t tempsVert;     // Temps phase verte en ms
    uint8_t repetitions;    // Nombre de répétitions (cycles Rouge->Vert)
};

/**
 * Liste des disciplines prédéfinies
 */
constexpr uint8_t DISCIPLINE_COUNT = 9;

const Discipline DISCIPLINES[DISCIPLINE_COUNT] = {
    
    // 1: Standard 10s
    {"Standard 10s", 7000, 10000, 1},
    // 2: Standard 20s
    {"Standard 20s", 7000, 20000, 1},
    // 3: Standard 150s
    {"Standard 150s", 7000, 150000, 1},
    // 4: Precision 300s (5 minutes)
    {"Precision 300s", 7000, 300000, 1},
        
    // 5: Duel 3/7 (3 secondes, 5 répétitions)
    {"Duel 3/7", 7000, 3000, 5},    

    // 6: Vitesse Olympique 4s 
    {"VO 4s", 7000, 4000, 1},
    // 7: Vitesse Olympique 6s 
    {"VO 6s", 7000, 6000, 1},
    // 8: Vitesse Olympique 8s 
    {"VO 8s", 7000, 8000, 1},

    
    // 9: Partie personnalisée (valeurs par défaut modifiables)
    {"Partie perso.", 3000, 3000, 3}
};

/**
 * Discipline personnalisée (modifiable à runtime)
 */
struct CustomDiscipline {
    uint32_t tempsRouge = 3000;
    uint32_t tempsVert = 3000;
    uint8_t repetitions = 3;
};

#endif  // DISCIPLINES_H
