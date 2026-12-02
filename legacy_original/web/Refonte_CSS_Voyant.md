# Refonte CSS Voyant — 13 février 2026

## Objectif
Unification du CSS entre le **Voyant** et le **Centralisateur** (référence).  
Le fichier `web/Utils/style.css` est désormais **identique** à celui du centralisateur.

---

## Modifications effectuées

### 1. Portail.js — Refactorisation des variables overlay

Les 8 variables `--overlay-*` ont été remplacées par des variables existantes :

| Ancienne variable | Nouvelle variable |
|-------------------|-------------------|
| `--overlay-strong` | `--color-bg-page` |
| `--overlay-strong-soft` | `--color-bg-app` |
| `--overlay-card-bg` | `--color-surface-alt` |
| `--overlay-card-highlight-bg` | `#fff` (valeur littérale) |
| `--overlay-card-highlight-text` | `#000` (valeur littérale) |
| `--overlay-muted-text` | `--color-muted` |
| `--overlay-primary-bg` | `--color-primary` |
| `--overlay-primary-shadow` | `--color-primary-light-border` |

**Fichier modifié** : `web/Utils/Portail.js`

---

### 2. Renommage des variables CSS

10 variables renommées pour correspondre aux conventions du centralisateur :

| Ancienne variable | Nouvelle variable |
|-------------------|-------------------|
| `--color-primary-strong` | `--color-primary-dark` |
| `--color-success-strong` | `--color-success-bright` |
| `--color-primary-soft-bg` | `--color-primary-light-bg` |
| `--color-primary-soft-border` | `--color-primary-light-border` |
| `--color-error-soft-text` | `--color-error-light-text` |
| `--color-error-soft-bg` | `--color-error-light-bg` |
| `--color-error-soft-border` | `--color-error-light-border` |
| `--color-success-alt-bg` | `--color-success-light-bg` |
| `--color-success-alt-border` | `--color-success-light-border` |
| `--status-muted` | `--color-muted` |

**Fichiers modifiés** :
- `web/Game/Game.html` (styles inline)
- `web/index.html` (styles inline)
- `web/Wifi.js` (RSSI display)

---

### 3. Suppression des variables inutilisées

Variables supprimées (étaient déclarées mais non utilisées) :

- `--color-surface`
- `--status-success-bg`, `--status-success-text`
- `--status-error-bg`, `--status-error-text`
- `--status-info-bg`, `--status-info-text`
- `--status-connected-text`, `--status-disconnected-text`
- Toutes les variables `--overlay-*` (8 variables)

---

### 4. Copie du CSS centralisateur

Le fichier `centralisateur_web/utils/style.css` a été copié vers `web/Utils/style.css`.

**Avantage** : Les deux projets partagent désormais le même CSS, facilitant les mises à jour futures.

---

## Vérification

Pour confirmer qu'il ne reste plus d'anciennes variables :

```powershell
grep -r "overlay-muted-text|overlay-primary|overlay-card-highlight|soft-bg|soft-border|-strong|status-muted" web/
```

Résultat attendu : **0 correspondances** (hors commentaires)
