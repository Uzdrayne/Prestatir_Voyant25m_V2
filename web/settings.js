(() => {
  'use strict';
  const api = window.prestatir;
  const $ = id => document.getElementById(id);
  const SAVE_TIMEOUT_MS = 6000;
  let draft = null;         // valeurs en cours de saisie
  let baseline = null;      // valeurs enregistrées sur le voyant
  let saving = null;        // { revision, since } pendant un enregistrement
  let previewing = false;

  const ready = s => Boolean(s && s.discoveryReady);
  const characters = text => Array.from(text).length;
  const editable = s => Boolean(ready(s) && s.role !== 'follower' && s.settings
    && !['prepared', 'scheduled', 'running'].includes(s.series.state));
  const percentText = value => value + ' %';

  function dirty() {
    return Boolean(draft && baseline && (draft.name !== baseline.name
      || draft.red !== baseline.red || draft.green !== baseline.green));
  }
  function fromStatus(s) {
    return {name: s.settings.name, red: s.settings.redPercent, green: s.settings.greenPercent};
  }

  // L'aperçu allume les couleurs cochées, à la luminosité de leur curseur, tant que la page reste
  // ouverte sur ce réglage : un rafraîchissement régulier empêche le voyant de les éteindre.
  const PREVIEW_REFRESH_MS = 1000;
  const lit = {red: false, green: false};
  let previewTimer = 0;
  function sendPreview() {
    if (!draft || !editable(api.status)) return;
    if (api.sendSettings({mode: 'preview', red: draft.red, green: draft.green,
      litRed: lit.red, litGreen: lit.green})) previewing = true;
  }
  function stopPreview() {
    clearInterval(previewTimer);
    previewTimer = 0;
    if (previewing) {
      previewing = false;
      api.sendSettings({mode: 'preview-end'});
    }
  }
  function syncPreview() {
    if ((lit.red || lit.green) && editable(api.status)) {
      sendPreview();
      if (!previewTimer) previewTimer = setInterval(sendPreview, PREVIEW_REFRESH_MS);
    } else {
      stopPreview();
    }
  }

  function render() {
    const s = api.status;
    const ok = ready(s);
    const canEdit = editable(s);
    $('settings-fields').disabled = !canEdit || Boolean(saving);
    $('settings-subtitle').textContent = !ok ? 'Voyant inconnu'
      : (s.role === 'leader' ? 'Maître' : 'Voyant') + ' · ' + api.shortId(s.self);
    const notice = $('settings-notice');
    notice.hidden = false;
    if (!s) notice.textContent = 'Connexion au voyant en cours…';
    else if (!ok) notice.textContent = 'Radio indisponible : les réglages ne peuvent pas être lus.';
    else if (s.role === 'follower') notice.textContent = 'Ce voyant est piloté par le maître : ouvrir ses réglages depuis le Wi-Fi du maître.';
    else if (!s.settings) notice.textContent = 'Ce voyant ne fournit pas ses réglages : mise à jour du firmware requise.';
    else if (['prepared', 'scheduled', 'running'].includes(s.series.state)) {
      notice.textContent = 'Réglages impossibles tant qu’une partie est préparée ou en cours.';
    } else notice.hidden = true;

    $('firmware-version').textContent = 'Firmware ' + (s && s.settings ? s.settings.firmware : '—');
    if (s && s.settings) {
      const stored = fromStatus(s);
      if (!baseline) {
        baseline = stored;
        draft = {...stored};
      } else if (baseline.name !== stored.name || baseline.red !== stored.red || baseline.green !== stored.green) {
        const unsaved = dirty();
        baseline = stored;
        if (!unsaved) draft = {...stored};
      }
      if (saving && s.settings.revision !== saving.revision) {
        if (s.settings.saveFailed) {
          saving = null;
          notice.hidden = false;
          notice.textContent = 'Enregistrement impossible : la mémoire du voyant n’a pas confirmé l’écriture.';
        } else {
          saving = null;
          stopPreview();
          location.assign('/');
          return;
        }
      }
    }
    if (draft) {
      const input = $('name-input');
      if (input.value !== draft.name) input.value = draft.name;
      $('name-count').textContent = characters(draft.name) + ' / 20';
      $('red-slider').value = String(draft.red);
      $('green-slider').value = String(draft.green);
      $('red-value').textContent = percentText(draft.red);
      $('green-value').textContent = percentText(draft.green);
    }
    $('save-settings').disabled = !canEdit || !dirty() || Boolean(saving) || characters(draft ? draft.name : '') > 20;
    $('save-settings').textContent = saving ? 'Enregistrement…' : 'Sauvegarder';
    if (!canEdit && (lit.red || lit.green)) {
      lit.red = lit.green = false;
      stopPreview();
    }
    $('red-lit').checked = lit.red;
    $('green-lit').checked = lit.green;
  }

  function setDraft(change) {
    if (!draft) return;
    draft = {...draft, ...change};
    render();
  }
  $('name-input').addEventListener('input', event => setDraft({name: event.target.value}));
  for (const color of ['red', 'green']) {
    $(color + '-slider').addEventListener('input', event => {
      setDraft({[color]: Number(event.target.value)});
      syncPreview();
    });
    $(color + '-lit').addEventListener('change', event => {
      lit[color] = Boolean(event.target.checked);
      syncPreview();
    });
  }
  $('save-settings').addEventListener('click', () => {
    const s = api.status;
    if (!draft || !editable(s) || !dirty() || saving) return;
    saving = {revision: s.settings.revision, since: Date.now()};
    lit.red = lit.green = false;
    stopPreview();
    if (!api.sendSettings({mode: 'save', name: draft.name.trim(), red: draft.red, green: draft.green})) {
      saving = null;
    }
    render();
    setTimeout(() => {
      if (saving && Date.now() - saving.since >= SAVE_TIMEOUT_MS) {
        saving = null;
        const notice = $('settings-notice');
        notice.hidden = false;
        notice.textContent = 'Aucune confirmation reçue : vérifier les valeurs avant de quitter.';
        render();
      }
    }, SAVE_TIMEOUT_MS + 100);
  });
  $('cancel-settings').addEventListener('click', () => {
    stopPreview();
    location.assign('/');
  });
  $('settings-back').addEventListener('click', stopPreview);
  document.addEventListener('visibilitychange', () => {
    if (document.visibilityState === 'hidden') stopPreview();
    else syncPreview();
  });
  window.addEventListener('pagehide', stopPreview);
  document.addEventListener('prestatir-update', render);
  render();
})();
