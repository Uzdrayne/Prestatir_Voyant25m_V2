(() => {
  'use strict';
  const api = window.prestatir;
  const $ = id => document.getElementById(id);
  const el = (tag, cls, text) => {
    const node = document.createElement(tag);
    if (cls) node.className = cls;
    if (text !== undefined) node.textContent = text;
    return node;
  };
  const maxDevices = s => s.groupConfig?.maxDevices ?? 5;
  const canCreate = s => s.groupConfig?.enabled !== false && s.groupConfig?.canCreateGroup !== false;
  const CHAIN_MS = 12000;
  const sheet = $('sheet'), sheetBody = $('sheet-body'), toast = $('toast');
  let current = null, sheetKey = '', groupKey = '', nearKey = '', chain = null, lastOp = null, toastTimer = 0;
  // « Libéré » est retenu par voyant dans le navigateur : un voyant libéré n'est pas repris tout seul
  // au rechargement de la page.
  let autoCreateSuppressed = false;
  let releaseLoaded = false;
  const releaseKey = () => 'prestatir-released:' + (api.status ? api.status.self : '');
  function setSuppressed(value) {
    autoCreateSuppressed = value;
    try {
      if (value) sessionStorage.setItem(releaseKey(), '1');
      else sessionStorage.removeItem(releaseKey());
    } catch (error) { /* stockage indisponible : l'état reste en mémoire */ }
  }
  function loadRelease() {
    if (releaseLoaded || !api.status) return;
    releaseLoaded = true;
    try {
      autoCreateSuppressed = sessionStorage.getItem(releaseKey()) === '1';
    } catch (error) { /* stockage indisponible */ }
  }
  const ready = s => Boolean(s && s.discoveryReady);
  const byMac = (a, b) => (a.mac < b.mac ? -1 : a.mac > b.mac ? 1 : 0);
  const seconds = ms => Math.round(ms / 1000);
  // Les âges reçus datent de l'envoi de l'état : on y ajoute le temps écoulé depuis sa réception.
  let stampedStatus = null, stampedAt = 0;
  const aged = ms => ms + Math.max(0, Date.now() - stampedAt);

  function groupReadyForSeries(s) {
    return Boolean(ready(s) && s.role === 'leader' && !s.busy
      && api.canCommand('series-prepare')
      && s.series && !s.series.uncertain && (s.series.state === 'idle' || s.series.state === 'finished')
      && s.members.every(member => member.paired && member.reachable && member.clockReady));
  }
  function shouldViewSession(s) {
    return Boolean(s && s.series
      && (s.series.uncertain || ['prepared', 'scheduled', 'running'].includes(s.series.state)));
  }
  function canOpenSession(s) {
    return Boolean(ready(s) && s.role === 'leader' && s.series
      && (s.series.uncertain || ['prepared', 'scheduled', 'running'].includes(s.series.state)
        || (groupReadyForSeries(s) && api.canCommand())));
  }
  function seriesInProgress(s) {
    return Boolean(s && s.series && ['prepared', 'scheduled', 'running'].includes(s.series.state));
  }
  function showToast(text, isError) {
    toast.textContent = text;
    toast.className = isError ? 'err' : '';
    toast.hidden = false;
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => { toast.hidden = true; }, isError ? 8000 : 1500);
  }

  // Reprend le texte calculé par common.js ("Appairage : terminé"...) sans toast au chargement.
  function mirrorOperation() {
    if (!ready(api.status)) return;
    const node = $('operation-state'), text = node.textContent;
    if (lastOp === null) { lastOp = text; return; }
    if (text === lastOp) return;
    lastOp = text;
    if (text !== 'Aucune commande connue.') showToast(text, node.dataset.state === 'error');
  }

  // Groupe automatique : créer, attendre le rôle « leader », puis envoyer l'ordre voulu.
  function advanceChain() {
    if (!chain) return;
    const s = api.status;
    if (Date.now() - chain.since > CHAIN_MS || (ready(s) && (s.role === 'follower'
        || (s.role === 'free' && !canCreate(s))))) {
      if (chain.automatic) setSuppressed(true);
      chain = null;
      showToast('Création du groupe non confirmée. Réessayer.', true);
      render();
      return;
    }
    if (!ready(s) || !api.canCommand()) return;
    if (s.role === 'leader') {
      const { action, mac } = chain;
      chain = null;
      if (action) api.command(action, mac);
    } else if (s.role === 'free' && !chain.created) {
      chain.created = true;
      chain.since = Date.now();
      api.command('create');
    }
  }
  function ensureDefaultGroup() {
    const s = api.status;
    if (!ready(s) || !canCreate(s) || s.role !== 'free' || chain || autoCreateSuppressed) return;
    chain = { action: null, mac: '', automatic: true, created: false, since: Date.now() };
    setTimeout(advanceChain, CHAIN_MS + 500);
    advanceChain();
  }
  function runInGroup(action, mac) {
    const s = api.status;
    if (!ready(s)) return;
    if (s.role === 'leader') { api.command(action, mac); return; }
    if (s.role !== 'free' || !canCreate(s)) return;
    if (chain) {
      chain.action = action;
      chain.mac = mac;
      advanceChain();
      return;
    }
    setSuppressed(false);
    chain = { action, mac, automatic: false, created: false, since: Date.now() };
    setTimeout(advanceChain, CHAIN_MS + 500);
    advanceChain();
  }

  function canIdentify(mac) {
    const s = api.status;
    if (!ready(s) || s.role === 'follower' || seriesInProgress(s) || !api.canCommand()) return false;
    if (mac === s.self) return true;
    if (s.members.some(m => m.mac === mac)) return true;
    const device = s.devices.find(d => d.mac === mac);
    return Boolean(device && device.compatible && device.role === 'free');
  }
  const identify = mac => { if (canIdentify(mac)) api.command('identify', mac); };

  function bigButton(label, kind, onClick, disabled) {
    const node = el('button', 'big' + (kind ? ' ' + kind : ''), label);
    node.type = 'button';
    node.disabled = Boolean(disabled);
    node.addEventListener('click', onClick);
    return node;
  }
  const closeSheet = () => { if (sheet.open) sheet.close(); };

  function buildSheet() {
    sheetBody.replaceChildren();
    if (!current) return;
    const s = api.status, mac = current.mac;
    const actions = el('div', 'stack');
    const close = bigButton('Fermer', 'secondary', closeSheet);
    const add = (...nodes) => sheetBody.append(...nodes);
    if (!ready(s) && current.kind !== 'session') {
      add(el('h3', '', 'Groupe inconnu'), el('p', 'muted', 'Connexion ou radio indisponible. Nouvelle tentative automatique.'));
      actions.append(close);
    } else if (current.kind === 'device') {
      const member = s.members.find(m => m.mac === mac), device = s.devices.find(d => d.mac === mac);
      const full = s.members.length + 1 >= maxDevices(s);
      add(el('h3', '', api.label(mac)), el('p', 'mono', mac));
      if (member) { add(el('p', 'muted', 'Ce voyant fait maintenant partie du groupe.')); actions.append(close); }
      else if (!device) { add(el('p', 'muted', 'Ce voyant n’est plus détecté.')); actions.append(close); }
      else {
        add(el('p', 'muted', 'Le voyant physique clignote en vert pendant deux secondes. Est-ce bien celui que vous voulez ajouter ?'));
        if (full) add(el('p', 'warn-text', 'Le groupe est complet (' + maxDevices(s) + ' voyants).'));
        actions.append(
          bigButton('Ajouter au groupe', '', () => { closeSheet(); runInGroup('pair', mac); },
            !api.canCommand() || seriesInProgress(s) || full || !device.compatible || device.role !== 'free'
              || (s.role !== 'leader' && !canCreate(s)) || s.role === 'follower'),
          bigButton('Faire clignoter à nouveau', 'secondary', () => identify(mac), !canIdentify(mac)),
          bigButton('Annuler', 'secondary', closeSheet));
      }
    } else if (current.kind === 'member') {
      const m = s.members.find(x => x.mac === mac);
      add(el('h3', '', api.name(mac)), el('p', 'mono', mac));
      if (!m) { add(el('p', 'muted', 'Ce voyant n’est plus dans le groupe.')); actions.append(close); }
      else {
        add(el('p', 'muted', !m.paired ? 'Appairage non confirmé.' : m.reachable ? 'Appairé, vu récemment.' : 'Liaison ou appartenance non confirmée.'));
        actions.append(bigButton('Identifier (clignotement)', '', () => { closeSheet(); identify(mac); }, !canIdentify(mac)));
        if (!m.paired) actions.append(bigButton('Retenter l’appairage', 'secondary', () => { closeSheet(); api.command('pair', mac); }, !api.canCommand() || seriesInProgress(s)));
        actions.append(bigButton('Retirer du groupe', 'danger', () => { closeSheet(); api.command('unpair', mac); }, !api.canCommand() || seriesInProgress(s)), close);
      }
    } else if (current.kind === 'self') {
      const free = s.role === 'free';
      add(el('h3', '', 'Ce voyant'), el('p', 'mono', s.self),
        el('p', 'muted', free ? 'Voyant libre : un autre utilisateur peut le prendre.' : 'Maître du groupe.'));
      if (free && canCreate(s)) {
        actions.append(bigButton('Réutiliser dans mon groupe', '', () => {
          closeSheet();
          setSuppressed(false);
          update();
        }, !ready(s) || !api.canCommand() || s.role !== 'free'));
      }
      actions.append(bigButton('Identifier ce voyant', free ? 'secondary' : '', () => { closeSheet(); identify(s.self); }, !canIdentify(s.self)),
        bigButton('Réglages du voyant', 'secondary', () => { closeSheet(); location.assign('/settings.html'); }), close);
    } else if (current.kind === 'dissolve') {
      add(el('h3', '', 'Libérer le groupe ?'), el('p', 'muted', 'Tous les voyants redeviennent libres et reprennent l’affichage d’attente.'));
      actions.append(bigButton('Oui, libérer le groupe', 'danger', () => {
        closeSheet();
        setSuppressed(true);
        api.command('dissolve');
      }, !api.canCommand() || seriesInProgress(s) || s.role !== 'leader'),
        bigButton('Annuler', 'secondary', closeSheet));
    }
    add(actions);
  }
  function computeSheetKey() {
    const s = api.status, mac = current ? current.mac : '';
    const d = s && s.devices.find(x => x.mac === mac);
    return JSON.stringify([current, ready(s), s && s.role, s?.groupConfig, s && s.green, api.canCommand(), Boolean(chain),
      s && s.members.map(x => [x.mac, x.paired, x.reachable]), d && [d.compatible, d.role],
      $('operation-state').textContent, $('operation-targets').textContent]);
  }
  function openSheet(kind, mac) {
    current = { kind, mac: mac || '' };
    buildSheet();
    sheetKey = computeSheetKey();
    if (!sheet.open) sheet.showModal();
    if (kind === 'device') identify(mac);
  }
  sheet.addEventListener('click', event => { if (event.target === sheet) closeSheet(); });
  sheet.addEventListener('close', () => { current = null; sheetKey = ''; });

  // État d'un voyant du groupe : ready, sync, lost ou warn.
  function memberState(member) {
    if (!member.paired) return 'warn';
    if (!member.reachable) return 'lost';
    if (!member.clockReady) return 'sync';
    if (member.battery && !['disabled', 'normal'].includes(member.battery.state)) return 'warn';
    return 'ready';
  }
  function memberMeta(member, state) {
    const id = api.label(member.mac);
    if (state === 'warn') return id + ' · ' + (member.paired ? 'alimentation à vérifier' : 'appairage à retenter');
    if (state === 'lost') {
      return id + ' · perdu' + (member.battery ? ' · ' + seconds(aged(member.battery.ageMs)) + ' s' : '') + ' · dernière valeur';
    }
    if (state === 'sync') return id + ' · synchronisation…';
    return id + ' · prêt' + (api.batteryInfo(member.battery).stale ? ' · mesure périmée' : '');
  }
  function selfState(s, isLeader, isCreating) {
    if (!isLeader) return isCreating ? 'sync' : 'off';
    return !s.battery || ['disabled', 'normal'].includes(s.battery.state) ? 'ready' : 'warn';
  }

  function voyantRow(rank, name, meta, state, battery, onTap) {
    const node = el('button', 'voyant');
    node.type = 'button';
    node.dataset.state = state;
    const info = api.batteryInfo(battery);
    const text = el('span');
    text.append(el('span', 'name', name), el('span', 'meta', meta));
    const level = el('span', 'battery');
    level.dataset.level = info.level;
    const bar = el('span', 'bar');
    const fill = el('i');
    fill.setAttribute('style', '--level:' + (info.percent === null ? 0 : info.percent) + '%');
    bar.append(fill);
    level.append(el('span', '', info.text), bar);
    node.append(el('span', 'rank', String(rank)), text, level);
    node.addEventListener('click', onTap);
    return node;
  }

  function renderGroup(s, ok) {
    const isLeader = ok && s.role === 'leader';
    const isCreating = ok && s.role === 'free' && canCreate(s) && !autoCreateSuppressed;
    const members = isLeader ? s.members : [];
    const states = members.map(memberState);
    const own = ok ? selfState(s, isLeader, isCreating) : 'off';
    const total = members.length + 1;
    const readyCount = states.filter(state => state === 'ready').length + (own === 'ready' ? 1 : 0);
    const heading = $('group-heading');
    let tone = 'amber', text;
    if (!ok) text = 'Groupe inconnu · radio indisponible';
    else if (isCreating) text = 'Création du groupe…';
    else if (!isLeader) { text = 'Voyant libéré'; tone = ''; }
    else if (states.some(state => state === 'lost' || state === 'warn') || own === 'warn') {
      text = 'Groupe incomplet · ' + readyCount + ' sur ' + total;
    } else if (states.includes('sync')) text = 'Synchronisation · ' + readyCount + ' sur ' + total;
    else if (!members.length) { text = 'Voyant seul · prêt'; tone = 'green'; }
    else { text = 'Prêt · ' + total + ' sur ' + total; tone = 'green'; }
    heading.textContent = text;
    heading.dataset.tone = tone;

    $('group-count').textContent = isLeader ? total + ' / ' + maxDevices(s) : isCreating ? 'Création…' : '—';
    $('group-state').textContent = !ok ? 'Groupe inconnu : connexion ou radio indisponible.'
      : isLeader && members.length ? 'Touchez un voyant du groupe pour l’identifier, le retenter ou le retirer.'
      : isCreating ? 'Création automatique du groupe…'
      : !isLeader && !canCreate(s) ? 'Création de groupe désactivée sur ce voyant.'
      : autoCreateSuppressed ? 'Voyant libéré : un autre utilisateur peut le prendre. Touchez-le pour le réutiliser.'
      : 'Touchez un voyant à proximité pour l’ajouter à votre groupe.';

    // Bandeau d'incident : premier voyant perdu ou non appairé.
    const problem = members.find((member, index) => states[index] === 'lost' || !member.paired);
    const alert = $('group-alert');
    alert.hidden = !problem;
    if (problem) {
      const lost = problem.paired;
      const running = seriesInProgress(s);
      $('group-alert-title').textContent = api.name(problem.mac) + (lost ? ' injoignable' : ' non appairé');
      $('group-alert-text').textContent = !lost ? 'Appairage non confirmé. Départ impossible.'
        : (problem.battery ? 'Dernier signal il y a ' + seconds(aged(problem.battery.ageMs)) + ' s. ' : 'Dernier signal inconnu. ')
          + (running ? 'Le voyant poursuit sa séquence ; état non confirmé.' : 'Départ impossible.');
      const retry = $('group-alert-retry');
      retry.hidden = lost ? !canIdentify(problem.mac) : running;
      retry.disabled = !api.canCommand();
      retry.dataset.mac = problem.mac;
      retry.dataset.kind = lost ? 'identify' : 'pair';
    }

    const key = ok ? JSON.stringify([s.role, autoCreateSuppressed, own, s.battery, s.settings && s.settings.name,
      members.map((m, index) => [m.mac, states[index], memberMeta(m, states[index]), api.batteryInfo(m.battery)])])
      : 'unknown';
    if (key === groupKey) return;
    groupKey = key;
    const box = $('groupbox');
    const rows = [voyantRow(1, isLeader ? 'Maître' : isCreating ? 'Création…' : ok ? 'Libre' : 'Inconnu',
      (ok ? api.label(s.self) + ' · ' : '')
        + (own === 'ready' ? 'prêt' : own === 'warn' ? 'alimentation à vérifier'
        : isCreating ? 'création du groupe' : 'en attente'),
      own, ok ? s.battery : null, () => openSheet('self'))];
    members.forEach((m, index) => {
      rows.push(voyantRow(index + 2, api.name(m.mac), memberMeta(m, states[index]), states[index],
        m.battery, () => openSheet('member', m.mac)));
    });
    box.replaceChildren(...rows);
  }

  function renderReadiness(s, ok) {
    const state = $('readiness-state');
    if (!ok) {
      state.textContent = 'Disponibilité du groupe inconnue : connexion ou radio indisponible.';
      return;
    }
    if (s.role !== 'leader') {
      state.textContent = s.role === 'follower' ? 'Ce voyant est piloté par le maître.'
        : !canCreate(s) ? 'Création de groupe désactivée sur ce voyant.'
        : autoCreateSuppressed ? 'Voyant libéré ; le réutiliser ou ajouter un voyant le remet dans votre groupe.'
        : 'Création automatique du groupe…';
      return;
    }
    if (s.busy) {
      state.textContent = s.operation.rollingBack
        ? 'Préparation partielle : annulation des séances préparées en cours.'
        : 'Commande en cours ; disponibilité réévaluée ensuite.';
      return;
    }
    if (s.series.uncertain) {
      state.textContent = 'Annulation non confirmée : un voyant peut démarrer seul. Vérifiez tous les voyants.';
      return;
    }
    if (s.series.state === 'prepared') {
      state.textContent = 'Séance préparée mais non démarrée. Annulez-la pour modifier le groupe.';
      return;
    }
    if (s.operation.action === 'series-prepare' && s.operation.rollbackAttempted
        && !s.operation.rollbackComplete) {
      state.textContent = 'Échec de préparation : au moins une annulation n’est pas confirmée.';
      return;
    }
    if (s.series.state === 'scheduled') {
      state.textContent = 'Départ synchronisé programmé ; les voyants attendent l’échéance.';
      return;
    }
    if (s.series.state === 'running') {
      state.textContent = 'Séance en cours sur les voyants.';
      return;
    }
    if (s.series.state === 'finished') {
      state.textContent = 'Séance terminée. Vous pouvez préparer une nouvelle séance.';
      return;
    }
    const unpaired = s.members.find(member => !member.paired);
    if (unpaired) {
      state.textContent = 'Appairage non confirmé pour ' + api.name(unpaired.mac) + '.';
      return;
    }
    const unreachable = s.members.find(member => !member.reachable);
    if (unreachable) {
      state.textContent = 'Liaison non confirmée pour ' + api.name(unreachable.mac) + '.';
      return;
    }
    const unsynchronized = s.members.find(member => !member.clockReady);
    if (unsynchronized) {
      state.textContent = 'Horloge de ' + api.name(unsynchronized.mac)
        + ' en cours de mesure ou qualité insuffisante.';
      return;
    }
    if (!api.canCommand('series-prepare')) {
      state.textContent = 'Préparation indisponible : vérifiez la batterie et les commandes en attente.';
      return;
    }
    state.textContent = s.members.length
      ? 'Liaison et synchronisation prêtes. Vous pouvez choisir une discipline.'
      : 'Voyant seul prêt côté liaison et horloge. Vous pouvez choisir une discipline.';
  }

  function nearRow(device, available) {
    const row = el('div', 'near-row');
    const id = el('div', 'id', api.label(device.mac));
    const age = el('small', 'device-age');
    age.dataset.mac = device.mac;
    id.append(age);
    const info = api.batteryInfo(device.battery);
    const pct = el('span', 'pct', info.text);
    pct.dataset.level = info.level;
    row.append(id, pct);
    if (available) {
      const add = el('button', 'big secondary small', 'Ajouter');
      add.type = 'button';
      add.addEventListener('click', () => openSheet('device', device.mac));
      row.append(add);
    } else {
      row.append(el('span', 'hint', !device.compatible ? 'Mise à jour requise' : 'Occupé'));
    }
    return row;
  }
  function renderNearby(s, ok) {
    const near = $('near'), na = $('na'), empty = $('near-empty');
    const members = ok ? new Set(s.members.map(m => m.mac)) : new Set();
    const others = ok ? s.devices.filter(d => !members.has(d.mac)) : [];
    const avail = others.filter(d => d.compatible && d.role === 'free').sort(byMac);
    const unavail = others.filter(d => !(d.compatible && d.role === 'free')).sort(byMac);
    $('device-count').textContent = ok ? avail.length + (avail.length > 1 ? ' libres' : ' libre') : '—';
    empty.hidden = avail.length > 0;
    empty.textContent = !ok ? 'Liste indisponible. Nouvelle tentative automatique...'
      : s.devices.length === 0 ? 'Aucun autre voyant détecté.'
      : others.length === 0 ? 'Tous les voyants détectés sont dans votre groupe.'
      : 'Aucun voyant libre détecté.';
    $('na-box').hidden = unavail.length === 0;
    $('na-summary').textContent = 'Non disponibles (' + unavail.length + ')';
    const key = JSON.stringify([avail.map(d => [d.mac, api.batteryInfo(d.battery)]),
      unavail.map(d => [d.mac, d.compatible, d.role, api.batteryInfo(d.battery)])]);
    if (key !== nearKey) {
      nearKey = key;
      near.replaceChildren(...avail.map(d => nearRow(d, true)));
      na.replaceChildren(...unavail.map(d => nearRow(d, false)));
    }
    for (const node of document.querySelectorAll('.device-age')) {
      const d = ok && s.devices.find(x => x.mac === node.dataset.mac);
      node.textContent = d ? 'annonce il y a ' + (aged(d.ageMs) / 1000).toFixed(1) + ' s' : '';
    }
  }

  function render() {
    const s = api.status, ok = ready(s), follower = ok && s.role === 'follower';
    const pill = $('link-pill');
    pill.textContent = !s ? 'Connexion…' : !ok ? 'Radio indisponible' : 'Connecté';
    pill.dataset.state = ok ? 'ok' : 'warn';
    $('follower').hidden = !follower;
    $('group-section').hidden = follower;
    const cannotLead = ok && s.role === 'free' && !canCreate(s);
    $('near-section').hidden = follower || cannotLead;
    $('bottombar').hidden = follower || cannotLead;
    if (follower) {
      $('follower-text').textContent = 'Piloté par le maître ' + api.label(s.owner) + '. Utiliser son Wi-Fi.';
      closeSheet();
    } else {
      renderGroup(s, ok);
      renderReadiness(s, ok);
      renderNearby(s, ok);
    }
    $('open-session').disabled = !canOpenSession(s);
    $('open-session').textContent = shouldViewSession(s)
      ? 'Voir la séance' : 'Choisir une discipline';
    $('open-dissolve').hidden = !(ok && s.role === 'leader');
    $('open-dissolve').disabled = !api.canCommand() || seriesInProgress(s);
    const canCancelPreparation = Boolean(ok && s.role === 'leader' && s.series.state === 'prepared'
      && !s.series.uncertain);
    $('cancel-preparation').hidden = !canCancelPreparation;
    $('cancel-preparation').disabled = !canCancelPreparation || !api.canCommand('series-stop');
    if (sheet.open) {
      const key = computeSheetKey();
      if (key !== sheetKey) { sheetKey = key; buildSheet(); }
    }
  }
  function update() {
    if (api.status !== stampedStatus) { stampedStatus = api.status; stampedAt = Date.now(); }
    loadRelease(); render(); advanceChain(); ensureDefaultGroup(); mirrorOperation(); api.returnToStandby();
  }

  $('open-session').addEventListener('click', () => {
    const s = api.status;
    if (canOpenSession(s)) location.assign(shouldViewSession(s) ? '/game.html' : '/session.html');
  });
  $('open-dissolve').addEventListener('click', () => openSheet('dissolve'));
  $('group-alert-retry').addEventListener('click', event => {
    const { mac, kind } = event.currentTarget.dataset;
    if (kind === 'identify') identify(mac);
    else if (api.canCommand() && !seriesInProgress(api.status)) api.command('pair', mac);
  });
  $('cancel-preparation').addEventListener('click', () => {
    const s = api.status;
    if (!ready(s) || s.role !== 'leader' || !s.series || s.series.state !== 'prepared'
        || s.series.uncertain || !api.canCommand('series-stop')) {
      render();
      return;
    }
    api.command('series-stop');
  });
  document.addEventListener('prestatir-update', update);
  setInterval(() => { if (api.status) render(); }, 500);
  update();
})();
