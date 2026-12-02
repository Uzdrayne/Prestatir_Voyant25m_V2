(() => {
  'use strict';
  const api = window.prestatir;
  const deviceCount = document.getElementById('device-count');
  const devices = document.getElementById('devices');
  const emptyState = document.getElementById('empty-state');
  const search = document.getElementById('search');
  const drops = document.getElementById('drops');
  const template = document.getElementById('device-template');
  const members = document.getElementById('members');

  function button(label, action, mac, disabled) {
    const element = document.createElement('button');
    element.textContent = label;
    element.dataset.action = action;
    element.dataset.mac = mac;
    element.disabled = disabled;
    element.className = 'secondary';
    return element;
  }

  function render() {
    const status = api.status;
    const ready = Boolean(status && status.discoveryReady);
    const leader = ready && status.role === 'leader';
    const canCommand = api.canCommand();
    const groupState = document.getElementById('group-state');
    groupState.textContent = !ready ? 'Groupe inconnu : connexion ou radio indisponible.'
      : status.role === 'follower' ? 'Ce voyant est pilot\u00e9 par ' + api.name(status.owner) + '. Utiliser le Wi-Fi du ma\u00eetre.'
      : leader ? 'Ce voyant est le ma\u00eetre. ' + (status.members.length + 1) + ' / 5 places utilis\u00e9es.'
      : 'Aucun groupe. Cr\u00e9er un groupe pour appairer les autres voyants.';
    const create = document.getElementById('create-group');
    create.hidden = Boolean(ready && status.role !== 'free');
    create.disabled = !canCommand || status.role !== 'free';
    const dissolve = document.getElementById('dissolve-group');
    dissolve.hidden = !leader;
    dissolve.disabled = !canCommand;
    const identifyLocal = document.getElementById('identify-local');
    identifyLocal.disabled = !canCommand || status.role === 'follower';
    identifyLocal.dataset.mac = status ? status.self : '';
    members.replaceChildren();
    if (leader) {
      const local = document.createElement('li');
      local.textContent = 'Ce voyant \u2014 ma\u00eetre';
      members.append(local);
      for (const member of status.members) {
        const item = document.createElement('li');
        item.className = 'member-row';
        const description = document.createElement('span');
        description.textContent = api.name(member.mac) + ' \u2014 '
          + (!member.paired ? 'appairage non confirm\u00e9' : member.reachable ? 'appair\u00e9, vu r\u00e9cemment' : 'liaison ou appartenance non confirm\u00e9e');
        item.append(description);
        const controls = document.createElement('div');
        controls.className = 'actions';
        if (!member.paired) controls.append(button('Retenter', 'pair', member.mac, !canCommand));
        controls.append(button('Lib\u00e9rer', 'unpair', member.mac, !canCommand));
        item.append(controls);
        members.append(item);
      }
    }
    drops.textContent = status ? 'D\u00e9bordements de la file locale : ' + status.droppedEvents
      : 'Compteur de d\u00e9bordements indisponible.';
    devices.replaceChildren();
    deviceCount.textContent = ready ? String(status.devices.length) : '\u2014';
    const query = search.value.trim().toLowerCase();
    let visibleCount = 0;
    if (ready) {
      for (const device of status.devices) {
        const name = api.name(device.mac);
        if (query && !name.toLowerCase().includes(query) && !device.mac.toLowerCase().includes(query)) continue;
        const member = status.members.find(item => item.mac === device.mac);
        const card = template.content.cloneNode(true);
        card.querySelector('.device-name').textContent = name;
        card.querySelector('.device-mac').textContent = device.mac;
        card.querySelector('.device-age').textContent = '\u00c2ge de l\u2019annonce au dernier \u00e9tat : ' + (device.ageMs / 1000).toFixed(1) + ' s';
        card.querySelector('.detected').textContent = !device.compatible ? 'Mise \u00e0 jour requise'
          : member ? 'Dans ce groupe' : device.role === 'free' ? 'Libre' : 'Occup\u00e9';
        const identify = card.querySelector('.identify-button');
        identify.dataset.mac = device.mac;
        identify.disabled = !canCommand || !device.compatible || status.role === 'follower'
          || (device.role !== 'free' && !member);
        const pair = card.querySelector('.pair-button');
        pair.dataset.mac = device.mac;
        pair.hidden = Boolean(member);
        pair.disabled = !canCommand || !leader || !device.compatible || device.role !== 'free' || status.members.length >= 4;
        devices.append(card);
        visibleCount++;
      }
    }
    emptyState.hidden = visibleCount > 0;
    emptyState.textContent = !ready ? 'Liste indisponible. Nouvelle tentative automatique...'
      : status.devices.length === 0 ? 'Aucun autre voyant d\u00e9tect\u00e9.'
      : 'Aucun voyant ne correspond \u00e0 cette recherche.';
  }
  document.addEventListener('prestatir-update', render);
  search.addEventListener('input', render);
})();
