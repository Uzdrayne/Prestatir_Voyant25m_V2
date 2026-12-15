(() => {
  'use strict';
  const $ = id => document.getElementById(id);
  const errors = {
    busy: 'Voyant occupé. Libérez le groupe et arrêtez tout aperçu avant de réessayer.',
    target: 'Le voyant ou son démarrage a changé. Vérifiez le Wi-Fi puis rechargez la page.',
    format: 'Choisissez le fichier .bin signé exporté par Prestatir, pas le firmware USB.',
    profile: 'Ce fichier est prévu pour un autre profil de carte.',
    signature: 'Signature non reconnue par ce voyant.',
    'not-newer': 'Ce fichier est identique ou antérieur au firmware installé.',
    capacity: 'Image trop volumineuse ou partition de mise à jour absente.',
    hash: 'Intégrité du fichier non confirmée.',
    flash: 'Écriture en mémoire impossible.',
    image: 'Image ESP invalide.',
    boot: 'La nouvelle partition n’a pas pu être activée.',
    origin: 'Ouvrez cette page directement sur le Wi-Fi du voyant.'
  };
  let current, selected, verifying = false;

  function message(text, tone = '') {
    $('message').textContent = text;
    $('message').dataset.tone = tone;
  }

  function chooseEnabled(enabled) {
    $('file').disabled = $('choose').disabled = !enabled;
  }

  function display(info) {
    const b = info.build;
    return `v${info.version} · ${b.slice(6, 8)}/${b.slice(4, 6)}/${b.slice(0, 4)} à ${b.slice(9, 11)}:${b.slice(11, 13)}:${b.slice(13, 15)} UTC`;
  }

  async function read(path) {
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), 4000);
    try {
      const response = await fetch(path, {cache: 'no-store', signal: controller.signal});
      if (!response.ok) throw new Error(`HTTP ${response.status}`);
      return await response.json();
    } finally {
      clearTimeout(timer);
    }
  }

  async function connect() {
    $('retry').hidden = true;
    try {
      const info = await read('/api/ota');
      const status = await read('/api/status');
      if (!info.self || info.self !== status.self || info.bootId !== status.bootId) throw new Error(errors.target);
      $('device').textContent = `${status.settings.name || 'Voyant'} · ${info.self}`;
      $('profile').textContent = info.profile;
      $('current').textContent = display(info);
      if (!info.capacity) throw new Error(errors.capacity);
      if (info.active || status.busy || status.role !== 'free' || status.series.state !== 'idle'
          || status.series.uncertain || !['normal', 'disabled'].includes(status.battery.state)) {
        throw new Error('Mise à jour indisponible. Vérifiez la batterie et libérez ce voyant dans Groupe.');
      }
      current = info;
      chooseEnabled(true);
      message('Sélectionnez le fichier correspondant au profil affiché.');
    } catch (error) {
      message(`Vérification impossible. ${error.message}`, 'error');
      $('retry').hidden = false;
    }
  }

  async function inspect() {
    selected = null;
    $('candidate').hidden = $('progress').hidden = true;
    $('install').disabled = true;
    const file = $('file').files[0];
    if (!file) return message('Sélectionnez un fichier .bin.');
    chooseEnabled(false);
    try {
      const bytes = new Uint8Array(await file.slice(0, 180).arrayBuffer());
      const field = (start, end) => new TextDecoder().decode(bytes.slice(start, end)).replace(/\0+$/, '');
      const info = {profile: field(8, 40), version: field(40, 56), build: field(56, 72)};
      if (bytes.length !== 180 || field(0, 8) !== 'PTOTA001' || file.size <= 180
          || new DataView(bytes.buffer).getUint32(72, true) !== file.size - 180
          || !/^\d+\.\d+\.\d+$/.test(info.version) || !/^\d{8}T\d{6}Z$/.test(info.build)) {
        throw new Error(errors.format);
      }
      if (info.profile !== current.profile) throw new Error(errors.profile);
      if (file.size - 180 > current.capacity) throw new Error(errors.capacity);
      if (info.build <= current.build) throw new Error(errors['not-newer']);
      selected = {file, ...info};
      $('next').textContent = display(info);
      $('filename').textContent = `${file.name} · ${(file.size / 1048576).toFixed(2)} Mio`;
      $('candidate').hidden = false;
      $('install').disabled = false;
      message('Profil compatible. Le voyant vérifiera la signature et le contenu avant le redémarrage.');
    } catch (error) {
      message(error.message, 'error');
    } finally {
      chooseEnabled(true);
    }
  }

  async function verify() {
    verifying = true;
    $('retry').hidden = true;
    message('Installation à confirmer. Reconnectez-vous au Wi-Fi de ce voyant.');
    let detail = 'Voyant injoignable.';
    for (let i = 0; i < 12; ++i) {
      await new Promise(resolve => setTimeout(resolve, 2000));
      try {
        const info = await read('/api/ota');
        if (info.self !== current.self) {
          detail = 'Vous êtes connecté à un autre voyant.';
          break;
        }
        if (info.bootId !== current.bootId && info.profile === selected.profile
            && info.version === selected.version && info.build === selected.build) {
          $('current').textContent = display(info);
          $('back').hidden = false;
          $('progress').hidden = $('install').hidden = true;
          message('Mise à jour confirmée. Le voyant a redémarré avec la nouvelle version.', 'ok');
          return;
        }
        detail = `Version détectée : ${display(info)}.`;
      } catch (error) {
        detail = `Connexion indisponible : ${error.message}.`;
      }
    }
    $('back').hidden = false;
    $('progress').hidden = true;
    $('retry').hidden = false;
    message(`Installation non confirmée. ${detail} Vérifiez le Wi-Fi avant de réessayer la vérification.`, 'error');
  }

  function install() {
    if (!selected || $('install').disabled) return;
    const xhr = new XMLHttpRequest();
    xhr.open('POST', '/api/ota');
    xhr.setRequestHeader('Content-Type', 'application/octet-stream');
    xhr.setRequestHeader('X-Prestatir-Target', `${current.self}/${current.bootId}`);
    xhr.timeout = 180000;
    xhr.responseType = 'json';
    chooseEnabled(false);
    $('install').disabled = $('back').hidden = true;
    $('progress').hidden = false;
    $('progress').value = 0;
    message('Envoi en cours…');
    xhr.upload.onprogress = event => {
      if (!event.lengthComputable) return;
      const percent = Math.floor(100 * event.loaded / event.total);
      $('progress').value = percent;
      message(percent === 100 ? 'Envoi terminé. Vérification sur le voyant…' : `Envoi : ${percent} %`);
    };
    xhr.onload = () => {
      if (xhr.status === 202 && xhr.response?.rebooting === true) return verify();
      $('back').hidden = false;
      $('progress').hidden = true;
      chooseEnabled(true);
      message(errors[xhr.response?.error] || `Installation refusée (HTTP ${xhr.status}).`, 'error');
    };
    xhr.onerror = xhr.onabort = xhr.ontimeout = verify;
    xhr.send(selected.file);
  }

  $('choose').onclick = () => { $('file').value = ''; $('file').click(); };
  $('file').onchange = inspect;
  $('install').onclick = install;
  $('retry').onclick = () => verifying ? verify() : connect();
  connect();
})();
