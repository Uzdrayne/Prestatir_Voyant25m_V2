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
  const MAX_MEMBERS = 4;
  const CHAIN_MS = 12000;
  const sheet = $('sheet'), sheetBody = $('sheet-body'), toast = $('toast');
  let current = null, sheetKey = '', groupKey = '', nearKey = '', chain = null, lastOp = null, toastTimer = 0;
  let autoCreateSuppressed = false;
  const ready = s => Boolean(s && s.discoveryReady);
  const byMac = (a, b) => (a.mac < b.mac ? -1 : a.mac > b.mac ? 1 : 0);
  const shortId = mac => api.name(mac).split(' ').pop();

  function showToast(text, isError) {
    toast.textContent = text;
    toast.className = isError ? 'err' : '';
    toast.hidden = false;
    try { toast.showPopover(); } catch (e) { /* déjà ouvert ou non géré */ }
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => {
      toast.hidden = true;
      try { toast.hidePopover(); } catch (e) { /* ignoré */ }
    }, isError ? 8000 : 4000);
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
    if (Date.now() - chain.since > CHAIN_MS || (ready(s) && s.role === 'follower')) {
      if (chain.automatic) autoCreateSuppressed = true;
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
    if (!ready(s) || s.role !== 'free' || chain || autoCreateSuppressed) return;
    chain = { action: null, mac: '', automatic: true, created: false, since: Date.now() };
    setTimeout(advanceChain, CHAIN_MS + 500);
    advanceChain();
  }
  function runInGroup(action, mac) {
    const s = api.status;
    if (!ready(s)) return;
    if (s.role === 'leader') { api.command(action, mac); return; }
    if (s.role !== 'free') return;
    if (chain) {
      chain.action = action;
      chain.mac = mac;
      advanceChain();
      return;
    }
    autoCreateSuppressed = false;
    chain = { action, mac, automatic: false, created: false, since: Date.now() };
    setTimeout(advanceChain, CHAIN_MS + 500);
    advanceChain();
  }

  function canIdentify(mac) {
    const s = api.status;
    if (!ready(s) || s.role === 'follower' || !api.canCommand()) return false;
    if (mac === s.self) return true;
    const device = s.devices.find(d => d.mac === mac);
    return Boolean(device && device.compatible && (device.role === 'free' || s.members.some(m => m.mac === mac)));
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
    const actions = el('div', 'stack'), extra = [];
    const close = bigButton('Fermer', 'secondary', closeSheet);
    const add = (...nodes) => sheetBody.append(...nodes);
    if (!ready(s)) {
      add(el('h3', '', 'Groupe inconnu'), el('p', 'muted', 'Connexion ou radio indisponible. Nouvelle tentative automatique.'));
      actions.append(close);
    } else if (current.kind === 'device') {
      const member = s.members.find(m => m.mac === mac), device = s.devices.find(d => d.mac === mac);
      const full = s.members.length >= MAX_MEMBERS;
      add(el('h3', '', api.name(mac)), el('p', 'mono', mac));
      if (member) { add(el('p', 'muted', 'Ce voyant fait maintenant partie du groupe.')); actions.append(close); }
      else if (!device) { add(el('p', 'muted', 'Ce voyant n’est plus détecté.')); actions.append(close); }
      else {
        add(el('p', 'muted', 'Le voyant physique clignote en vert pendant deux secondes. Est-ce bien celui que vous voulez ajouter ?'));
        if (full) add(el('p', 'warn-text', 'Le groupe est complet (5 voyants).'));
        actions.append(
          bigButton('Ajouter au groupe', '', () => { closeSheet(); runInGroup('pair', mac); },
            !api.canCommand() || full || !device.compatible || device.role !== 'free' || s.role === 'follower'),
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
        if (!m.paired) actions.append(bigButton('Retenter l’appairage', 'secondary', () => { closeSheet(); api.command('pair', mac); }, !api.canCommand()));
        actions.append(bigButton('Retirer du groupe', 'danger', () => { closeSheet(); api.command('unpair', mac); }, !api.canCommand()), close);
      }
    } else if (current.kind === 'self') {
      add(el('h3', '', 'Ce voyant'), el('p', 'mono', s.self), el('p', 'muted', 'Maître du groupe.'));
      actions.append(bigButton('Identifier ce voyant', '', () => { closeSheet(); identify(s.self); }, !canIdentify(s.self)), close);
    } else if (current.kind === 'dissolve') {
      add(el('h3', '', 'Libérer le groupe ?'), el('p', 'muted', 'Tous les voyants redeviennent libres et reprennent l’affichage d’attente.'));
      actions.append(bigButton('Oui, libérer le groupe', 'danger', () => {
        closeSheet();
        autoCreateSuppressed = true;
        api.command('dissolve');
      }, !api.canCommand() || s.role !== 'leader'),
        bigButton('Annuler', 'secondary', closeSheet));
    } else if (current.kind === 'test') {
      const blocked = s.members.some(m => !m.paired || !m.reachable);
      add(el('h3', '', 'Test du vert'),
        el('p', 'muted', s.role === 'leader' ? 'Cibles : ce voyant et ' + s.members.length + ' autre(s) voyant(s).' : 'Cible : ce voyant seul (le groupe sera créé automatiquement).'),
        el('p', 'muted', 'Consigne verte locale : ' + (s.green ? 'allumée' : 'non allumée') + ' (hors identification).'));
      if (blocked) add(el('p', 'warn-text', 'Allumage bloqué : un voyant du groupe n’est pas appairé ou n’a pas été vu récemment.'));
      actions.append(
        bigButton('Allumer le vert', '', () => runInGroup('green-on'), !api.canCommand() || blocked || s.role === 'follower'),
        bigButton('Éteindre le vert', 'secondary', () => api.command('green-off'), s.role !== 'leader' || !api.canCommand()),
        close);
      const last = el('div', 'last-op');
      const state = $('operation-state');
      last.append(el('p', state.dataset.state === 'error' ? 'error-text' : '', state.textContent));
      const list = el('ul');
      for (const item of $('operation-targets').children) list.append(item.cloneNode(true));
      last.append(list, el('p', '', 'Ces tests éteignent le rouge. « Éteindre » met les deux sorties à zéro. Les ordres ne sont pas synchronisés : vérifier chaque confirmation et l’affichage réel. Pour retrouver l’affichage d’attente, libérer le groupe.'));
      extra.push(last);
    }
    add(actions, ...extra);
  }
  function computeSheetKey() {
    const s = api.status, mac = current ? current.mac : '';
    const d = s && s.devices.find(x => x.mac === mac);
    return JSON.stringify([current, ready(s), s && s.role, s && s.green, api.canCommand(), Boolean(chain),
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

  function slot(kind, icon, name, state, onTap) {
    const node = el('button', 'slot ' + kind);
    node.type = 'button';
    const iconNode = el('span', 'slot-icon', icon);
    iconNode.setAttribute('aria-hidden', 'true');
    node.append(iconNode, el('span', 'slot-name', name), el('span', 'slot-state', state));
    node.addEventListener('click', onTap);
    return node;
  }
  function renderGroup(s, ok) {
    const isLeader = ok && s.role === 'leader';
    const isCreating = ok && s.role === 'free' && !autoCreateSuppressed;
    $('group-count').textContent = isLeader ? (s.members.length + 1) + ' / 5' : isCreating ? 'Création…' : '—';
    $('group-state').textContent = !ok ? 'Groupe inconnu : connexion ou radio indisponible.'
      : isLeader && s.members.length ? 'Touchez un voyant du groupe pour l’identifier, le retenter ou le retirer.'
      : isCreating ? 'Création automatique du groupe…'
      : autoCreateSuppressed ? 'Groupe libéré. Touchez un voyant à proximité pour l’ajouter.'
      : 'Touchez un voyant à proximité pour l’ajouter à votre groupe.';
    const key = ok ? JSON.stringify([s.role, autoCreateSuppressed, s.members.map(m => [m.mac, m.paired, m.reachable])]) : 'unknown';
    if (key === groupKey) return;
    groupKey = key;
    const box = $('groupbox');
    box.replaceChildren(slot('self', '★', 'Moi', isLeader ? 'Maître' : isCreating ? 'Création…' : ok ? 'Libre' : 'Inconnu', () => openSheet('self')));
    if (!ok) return;
    for (const m of s.members) {
      box.append(slot(!m.paired ? 'warn' : m.reachable ? 'ok' : 'off', !m.paired ? '⚠' : m.reachable ? '●' : '○',
        shortId(m.mac), !m.paired ? 'À retenter' : m.reachable ? 'Appairé' : 'Injoignable', () => openSheet('member', m.mac)));
    }
  }

  function renderReadiness(s, ok) {
    const state = $('readiness-state');
    if (!ok) {
      state.textContent = 'Disponibilité du groupe inconnue : connexion ou radio indisponible.';
      return;
    }
    if (s.role !== 'leader') {
      state.textContent = s.role === 'follower' ? 'Ce voyant est piloté par le maître.'
        : autoCreateSuppressed ? 'Groupe libéré ; une action de groupe le recréera.'
        : 'Création automatique du groupe…';
      return;
    }
    if (s.busy) {
      state.textContent = 'Commande en cours ; disponibilité réévaluée ensuite.';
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
    state.textContent = s.members.length
      ? 'Liaison et synchronisation prêtes. La discipline reste à choisir.'
      : 'Voyant seul prêt côté liaison et horloge. La discipline reste à choisir.';
  }

  function deviceCard(device, available) {
    const item = el('li');
    const card = el('button', 'card' + (available ? '' : ' unavailable'));
    card.type = 'button';
    const text = el('div');
    const age = el('small', 'device-age');
    age.dataset.mac = device.mac;
    text.append(el('b', '', api.name(device.mac)), el('small', '', device.mac), age);
    card.append(text, el('span', 'tag', available ? 'Libre' : !device.compatible ? 'Mise à jour requise' : 'Occupé'));
    if (available) card.addEventListener('click', () => openSheet('device', device.mac));
    else card.disabled = true;
    item.append(card);
    return item;
  }
  function renderNearby(s, ok) {
    const near = $('near'), na = $('na'), empty = $('near-empty');
    const members = ok ? new Set(s.members.map(m => m.mac)) : new Set();
    const others = ok ? s.devices.filter(d => !members.has(d.mac)) : [];
    const avail = others.filter(d => d.compatible && d.role === 'free').sort(byMac);
    const unavail = others.filter(d => !(d.compatible && d.role === 'free')).sort(byMac);
    $('device-count').textContent = ok ? String(avail.length) : '—';
    empty.hidden = avail.length > 0;
    empty.textContent = !ok ? 'Liste indisponible. Nouvelle tentative automatique...'
      : s.devices.length === 0 ? 'Aucun autre voyant détecté.'
      : others.length === 0 ? 'Tous les voyants détectés sont dans votre groupe.'
      : 'Aucun voyant libre détecté.';
    $('na-box').hidden = unavail.length === 0;
    $('na-summary').textContent = 'Non disponibles (' + unavail.length + ')';
    const key = JSON.stringify([avail.map(d => d.mac), unavail.map(d => [d.mac, d.compatible, d.role])]);
    if (key !== nearKey) {
      nearKey = key;
      near.replaceChildren(...avail.map(d => deviceCard(d, true)));
      na.replaceChildren(...unavail.map(d => deviceCard(d, false)));
    }
    for (const node of document.querySelectorAll('.device-age')) {
      const d = ok && s.devices.find(x => x.mac === node.dataset.mac);
      node.textContent = d ? 'dernière annonce il y a ' + (d.ageMs / 1000).toFixed(1) + ' s' : '';
    }
  }

  function render() {
    const s = api.status, ok = ready(s), follower = ok && s.role === 'follower';
    const pill = $('link-pill');
    pill.textContent = !s ? 'Connexion…' : !ok ? 'Radio indisponible' : 'En ligne';
    pill.dataset.state = ok ? 'ok' : 'warn';
    $('follower').hidden = !follower;
    $('group-section').hidden = follower;
    $('near-section').hidden = follower;
    $('bottombar').hidden = follower;
    if (follower) {
      $('follower-text').textContent = 'Ce voyant est piloté par ' + api.name(s.owner) + '. Utiliser le Wi-Fi du maître.';
      closeSheet();
    } else {
      renderGroup(s, ok);
      renderReadiness(s, ok);
      renderNearby(s, ok);
    }
    $('open-test').disabled = !ok;
    $('open-dissolve').hidden = !(ok && s.role === 'leader');
    $('open-dissolve').disabled = !api.canCommand();
    $('drops').textContent = s ? 'Débordements de la file locale : ' + s.droppedEvents : 'Compteur de débordements indisponible.';
    if (sheet.open) {
      const key = computeSheetKey();
      if (key !== sheetKey) { sheetKey = key; buildSheet(); }
    }
  }
  function update() { render(); advanceChain(); ensureDefaultGroup(); mirrorOperation(); }

  $('open-test').addEventListener('click', () => openSheet('test'));
  $('open-dissolve').addEventListener('click', () => openSheet('dissolve'));
  document.addEventListener('prestatir-update', update);
  update();
})();
