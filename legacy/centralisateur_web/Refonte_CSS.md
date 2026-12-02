# Refonte CSS — style.css

> Date : 13 février 2026

## Résumé

Refonte complète du fichier `web/utils/style.css` : centralisation de tous les styles inline éparpillés dans les pages HTML, suppression des variables inutilisées, renommage des variables ambiguës, élimination des doublons et fusion des styles similaires.

---

## 1. Nettoyage des variables CSS

### 1.1 Variables supprimées (17 — inutilisées)

| Variable supprimée | Raison |
|---|---|
| `--color-surface` | Jamais référencée (seule `--color-surface-alt` est utilisée) |
| `--overlay-strong` | Non référencée |
| `--overlay-strong-soft` | Non référencée |
| `--overlay-card-bg` | Non référencée |
| `--overlay-card-highlight-bg` | Non référencée |
| `--overlay-card-highlight-text` | Non référencée |
| `--overlay-muted-text` | Non référencée |
| `--overlay-primary-bg` | Non référencée |
| `--overlay-primary-shadow` | Non référencée |
| `--status-success-bg` | Non référencée (doublon avec `--color-success-bg`) |
| `--status-success-text` | Non référencée |
| `--status-error-bg` | Non référencée |
| `--status-error-text` | Non référencée |
| `--status-info-bg` | Non référencée |
| `--status-info-text` | Non référencée |
| `--status-connected-text` | Non référencée |
| `--status-disconnected-text` | Non référencée |

### 1.2 Variables renommées (10)

| Ancien nom | Nouveau nom | Raison |
|---|---|---|
| `--color-success-strong` | `--color-success-bright` | "strong" trop vague, c'est la teinte vive (#34d399) |
| `--color-primary-strong` | `--color-primary-dark` | C'est le bleu foncé (#1d4ed8) du gradient bouton |
| `--color-error-soft-text` | `--color-error-light-text` | Uniformisation des suffixes |
| `--color-error-soft-bg` | `--color-error-light-bg` | Uniformisation |
| `--color-error-soft-border` | `--color-error-light-border` | Uniformisation |
| `--color-success-alt-bg` | `--color-success-light-bg` | Remplacement de "alt" par "light" |
| `--color-success-alt-border` | `--color-success-light-border` | Idem |
| `--color-primary-soft-bg` | `--color-primary-light-bg` | Remplacement de "soft" par "light" |
| `--color-primary-soft-border` | `--color-primary-light-border` | Idem |
| `--status-muted` | `--color-muted` | Unification sous le namespace `--color-*` |

### 1.3 Réorganisation

Les variables sont maintenant regroupées en 10 sections commentées dans `:root` et `[data-theme="light"]` :

```
1.1 Base (bg-page, bg-app, surface-alt, bg-input, radius)
1.2 Text (text, text-muted, muted)
1.3 Brand / Primary (primary, primary-dark, primary-light-bg/border)
1.4 Success (success, success-bright, success-bg/border, success-light-bg/border)
1.5 Warning (warning, warning-bg, warning-glow)
1.6 Error (error, error-bg, error-glow, error-light-*)
1.7 Borders (border, border-card)
1.8 Shadow & Overlay (shadow-default, overlay-bg)
1.9 Device Status (status-online-bg, connected-bg, rejected-bg, unavailable-bg)
1.10 Components (neon-bg-opacity, switch-thumb-bg)
```

---

## 2. Migration des styles inline

Tous les blocs `<style>` inline ont été supprimés des fichiers HTML et centralisés dans `style.css`.

### 2.1 Game_VL25m.html → style.css

**70 lignes supprimées** — migrées en section "GAME: Status Indicators & Color Classes" :

- `.status-indicator`, `.status-indicator::before`, `.status-active::before`
- `.color-brand`, `.color-error`, `.color-success`, `.color-muted`, `.color-warning`
- `.btn-main.color-brand`, `.btn-main.color-error`, `.btn-main.color-warning`
- **`.color-pending` fusionnée dans `.color-warning`** (100% identiques)
- **`@keyframes glow` supprimé** (code mort, jamais référencé)
- **`.btn-main.color-pending` supprimé** (doublon de `.btn-main.color-warning`)

### 2.2 index.html → style.css

Section "LANDING PAGE: Hero & Features" :

- `.hero`, `.hero-logo`, `.hero h2`, `.hero p`
- `.features-grid`, `.feature-card`, `.feature-card:hover`
- `.icon-box`, `.feature-card h3`, `.feature-card p`
- `footer`
- Media query hero responsive

### 2.3 Dashboard.html → `<style>` entièrement supprimé

Les classes `.menu-container`, `.menu-btn`, `.menu-btn:hover`, `.footer-sys` existaient déjà dans `style.css`. Le doublon a été supprimé. Seul ajout : `cursor: pointer` dans `.menu-btn`.

### 2.4 Wifi.html → style.css

Section "STATUS MESSAGES" :

- `.status-message`, `.status-success`, `.status-error`, `.status-info`
- `.status-connected`, `.status-disconnected`

---

## 3. Classes utilitaires ajoutées

| Classe | Propriété | Remplace |
|---|---|---|
| `.text-muted` | `color: var(--color-text-muted)` | `style="color:var(--color-text-muted)"` inline |
| `.text-primary` | `color: var(--color-primary)` | `style="color:var(--color-primary)"` inline |
| `.hidden` | `display: none` | `style="display:none"` inline |

> La classe `.badge-default` initialement créée a été supprimée car identique à `.color-muted`.

---

## 4. Fusions de styles similaires

### 4.1 Badge IDs groupés

```css
/* Avant : 3 règles séparées identiques */
#hardwareTypeBadge { position: fixed; top: 45px; right: 25px; z-index: 2000; }
#devicesStatusBadge { position: fixed; top: 45px; right: 25px; z-index: 2000; }
#activeModeBadge    { position: fixed; top: 45px; right: 25px; z-index: 2000; }

/* Après : 1 sélecteur groupé */
#hardwareTypeBadge, #devicesStatusBadge, #activeModeBadge { position: fixed; top: 45px; right: 25px; z-index: 2000; }
```

### 4.2 Base commune `::before` pour status badges

```css
/* Les propriétés partagées (content, width, height, border-radius) sont factorisées */
.status-online::before, .status-offline::before { content: ""; width: 8px; height: 8px; border-radius: 50%; }
```

### 4.3 Base commune pour les cartes

```css
/* Avant : .feature-card et .stat-card dupliquaient les props de bg/border/radius */

/* Après : sélecteur groupé pour la base */
.device-card, .discipline-card, .feature-card, .stat-card {
  background: var(--color-surface-alt);
  border: 1px solid var(--color-border-card);
  border-radius: var(--radius);
}
/* Seuls les overrides (padding, transition) restent spécifiques */
```

### 4.4 Keyframe `pulse-glow` unifié

```css
/* Avant : @keyframes pulse-red + @keyframes pulse-yellow (structure identique, couleur différente) */

/* Après : 1 seul keyframe paramétrable via --pulse-color */
@keyframes pulse-glow {
  0% { box-shadow: 0 0 0 0 var(--pulse-color, currentColor); }
  70% { box-shadow: 0 0 0 10px transparent; }
  100% { box-shadow: 0 0 0 0 transparent; }
}

/* Usage : */
.status-offline { --pulse-color: var(--color-error-glow); animation: pulse-glow 2s infinite; }
.btn-flash.flashing { --pulse-color: var(--color-warning-glow); animation: pulse-glow 1s infinite; }
```

---

## 5. Propagation dans les fichiers JS

| Fichier | Changements |
|---|---|
| `Game_VL25m.js` | `--color-success-strong` → `--color-success-bright`, `color-pending` → `color-warning` |
| `disciplines_VL25m.js` | `--color-success-strong` → `--color-success-bright` |
| `dashboard.js` | `--color-success-strong` → `--color-success-bright`, `--color-primary-soft-*` → `--color-primary-light-*` |
| `devices.js` | `--color-primary-soft-*` → `--color-primary-light-*`, `pulse-yellow` → `pulse-glow` + `--pulse-color` |
| `Wifi.js` | `--status-muted` → `--color-muted` |

---

## 6. Propagation dans les fichiers HTML

| Fichier | Changements principaux |
|---|---|
| `Game_VL25m.html` | Bloc `<style>` supprimé, `badge-default` → `color-muted`, inline `color:var(--color-text-muted)` → `.text-muted` |
| `index.html` | Bloc `<style>` supprimé, `style="color:var(--color-primary)"` → `.text-primary` |
| `Dashboard.html` | Bloc `<style>` doublon supprimé, `badge-default` → `color-muted` |
| `Wifi.html` | Bloc `<style>` supprimé, `style="color:var(--color-primary)"` → `.text-primary` |
| `devices.html` | `badge-default` → `color-muted`, `style="display:none"` → `.hidden`, `.text-muted` |
| `disciplines_VL25m.html` | `badge-default` → `color-muted`, `.text-muted` |
| `ConfigPerso_VL25m.html` | `.text-muted`, `.text-primary` |

---

## 7. Structure finale de style.css

```
Section                                          Lignes approx.
──────────────────────────────────────────────────────────────
1. CSS Variables — Dark theme (:root)              ~60
2. CSS Variables — Light theme ([data-theme])      ~50
3. Reset & Base                                    ~10
4. Layout (app, container)                         ~5
5. Header & Navigation                             ~5
6. Connection badges (#connectionStatusBadge...)   ~15
7. Status online/offline + keyframes               ~20
8. Stats grid                                      ~5
9. Forms (inputs, selects)                         ~5
10. Buttons                                        ~10
11. Cards (base commune)                           ~10
12. Responsive layouts                             ~5
13. Toast notifications                            ~10
14. Theme toggle                                   ~10
15. Responsive @media max-600px                    ~3
16. Bouton step (+/-)                              ~3
17. Slider (range)                                 ~8
18. Switch (toggle)                                ~8
19. Menu principal (dashboard)                     ~5
20. Page Game (timer, controls)                    ~15
21. Game: Status Indicators & Color Classes        ~50
22. Landing page (hero, features, footer)          ~35
23. Status messages (Wifi page)                    ~8
24. Utilities (.text-muted, .text-primary, .hidden)~3
──────────────────────────────────────────────────────────────
Total                                              ~420 lignes
```

---

## Bilan

| Métrique | Avant | Après |
|---|---|---|
| Variables CSS définies | ~55 × 2 (dark+light) | ~38 × 2 |
| Blocs `<style>` inline | 4 fichiers HTML | 0 |
| Classes dupliquées | 5 (.menu-btn, .footer-sys...) | 0 |
| Keyframes dupliqués | 2 (pulse-red, pulse-yellow) | 0 (→ pulse-glow) |
| Code mort | @keyframes glow, .color-pending | Supprimé |
| Classes utilitaires | 0 | 3 (.text-muted, .text-primary, .hidden) |
