(() => {
  'use strict';
  const macPattern = /^(?:[0-9A-F]{2}:){5}[0-9A-F]{2}$/i;
  const roles = ['free', 'leader', 'follower'];
  const results = {
    ok: 'confirm\u00e9', busy: 'voyant occup\u00e9', 'not-member': 'appartenance non reconnue',
    unavailable: 'voyant absent, incompatible ou appartenance incertaine',
    full: 'limite atteinte', stale: 'commande p\u00e9rim\u00e9e', invalid: 'commande invalide',
    timeout: 'aucune confirmation re\u00e7ue'
  };
  const actions = {
    create: 'Cr\u00e9ation du groupe', pair: 'Appairage', unpair: 'Lib\u00e9ration du voyant',
    identify: 'Identification', 'green-on': 'Allumage du vert', 'green-off': 'Extinction du vert',
    dissolve: 'Lib\u00e9ration du groupe'
  };
  let status = null;
  let sending = false;
  let pending = null;
  let lastBoot = null;
  const errorElement = document.getElementById('action-error');

  function showError(text) {
    errorElement.hidden = !text;
    errorElement.textContent = text;
  }

  function validate(value) {
    const mac = text => typeof text === 'string' && macPattern.test(text);
    const unsigned = number => Number.isInteger(number) && number >= 0 && number <= 0xffffffff;
    if (!value || typeof value.ap !== 'string' || typeof value.discoveryReady !== 'boolean'
        || !mac(value.self) || !mac(value.owner) || !roles.includes(value.role)
        || !unsigned(value.groupId) || !unsigned(value.bootId) || typeof value.green !== 'boolean'
        || typeof value.busy !== 'boolean' || !unsigned(value.droppedEvents)
        || !Array.isArray(value.devices) || value.devices.length > 16
        || !value.devices.every(device => device && mac(device.mac) && unsigned(device.ageMs)
          && typeof device.compatible === 'boolean' && roles.includes(device.role))
        || !Array.isArray(value.members) || value.members.length > 4
        || !value.members.every(member => member && mac(member.mac)
          && typeof member.paired === 'boolean' && typeof member.reachable === 'boolean')
        || !value.operation || !unsigned(value.operation.requestId)
        || !Object.hasOwn(actions, value.operation.action)
        || typeof value.operation.running !== 'boolean' || !Object.hasOwn(results, value.operation.result)
        || !Array.isArray(value.operation.targets) || value.operation.targets.length > 5
        || !value.operation.targets.every(target => target && mac(target.mac)
          && ['pending', 'confirmed', 'rejected', 'unconfirmed'].includes(target.confirmation)
          && Object.hasOwn(results, target.result))) {
      throw new Error('R\u00e9ponse de diagnostic invalide');
    }
    return value;
  }

  function renderCommon() {
    const connection = document.getElementById('connection');
    const operationState = document.getElementById('operation-state');
    const targets = document.getElementById('operation-targets');
    document.getElementById('access-point').textContent = status ? status.ap : 'Identification non confirm\u00e9e';
    connection.dataset.state = status && status.discoveryReady ? 'connected' : 'error';
    if (status) {
      connection.textContent = status.discoveryReady ? 'Connexion au voyant \u00e9tablie'
        : 'Connexion \u00e9tablie, radio indisponible';
    }
    targets.replaceChildren();
    if (!status) {
      operationState.textContent = 'R\u00e9sultat inconnu : connexion interrompue.';
    } else {
      const operation = status.operation;
      operationState.textContent = sending ? 'Envoi en cours...'
        : pending && pending.id !== operation.requestId ? 'Commande en attente de traitement...'
        : !operation.requestId ? 'Aucune commande connue.'
        : actions[operation.action] + ' : ' + (operation.running ? 'confirmations en cours...'
          : operation.result === 'ok' ? 'termin\u00e9e' : results[operation.result]);
      operationState.dataset.state = operation.result === 'ok' ? '' : 'error';
      for (const target of operation.targets) {
        const item = document.createElement('li');
        const label = {pending: 'En attente', confirmed: 'Confirm\u00e9', rejected: 'Refus\u00e9', unconfirmed: 'NON CONFIRM\u00c9'};
        item.textContent = (target.mac === status.self ? 'Ce voyant' : window.prestatir.name(target.mac))
          + ' : ' + label[target.confirmation]
          + (target.result !== 'ok' ? ' (' + results[target.result] + ')' : '');
        item.className = target.confirmation === 'unconfirmed' || target.confirmation === 'rejected' ? 'error-text' : '';
        targets.append(item);
      }
    }
    document.dispatchEvent(new CustomEvent('prestatir-update'));
  }

  async function refresh() {
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 3000);
    try {
      const response = await fetch('/api/status', {cache: 'no-store', signal: controller.signal});
      if (!response.ok) throw new Error('HTTP ' + response.status);
      const next = validate(await response.json());
      if (lastBoot !== null && next.bootId !== lastBoot) {
        pending = null;
        showError('Le voyant a red\u00e9marr\u00e9. Les commandes pr\u00e9c\u00e9dentes ne sont plus confirm\u00e9es.');
      }
      lastBoot = next.bootId;
      status = next;
      if (pending && status.operation.requestId === pending.id && !status.operation.running && !status.busy) {
        pending = null;
      } else if (pending && Date.now() - pending.since > 10000) {
        pending = null;
        showError('R\u00e9sultat de la demande inconnu. Consulter le groupe et la derni\u00e8re commande avant de r\u00e9essayer.');
      }
    } catch (error) {
      status = null;
      document.getElementById('connection').textContent = 'Connexion interrompue : ' + error.message;
    } finally {
      clearTimeout(timeout);
      renderCommon();
      setTimeout(refresh, 1000);
    }
  }

  async function command(action, mac) {
    if (!window.prestatir.canCommand()) return;
    sending = true;
    showError('');
    renderCommon();
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 5000);
    try {
      const body = new URLSearchParams({action});
      if (mac) body.set('mac', mac);
      const response = await fetch('/api/action', {method: 'POST', body, signal: controller.signal});
      if (response.status !== 202) throw new Error('HTTP ' + response.status);
      const report = await response.json();
      if (!Number.isInteger(report.requestId) || report.requestId <= 0) throw new Error('R\u00e9ponse invalide');
      pending = {id: report.requestId, since: Date.now()};
    } catch (error) {
      showError('Envoi non confirm\u00e9 (' + error.message + '). L\u2019ordre a pu \u00eatre appliqu\u00e9 : v\u00e9rifier la derni\u00e8re commande.');
    } finally {
      clearTimeout(timeout);
      sending = false;
      renderCommon();
    }
  }

  window.prestatir = {
    get status() { return status; },
    canCommand: () => Boolean(status && status.discoveryReady && !status.busy && !sending && !pending),
    name: mac => 'Voyant ' + mac.replaceAll(':', '').slice(-6)
  };
  document.addEventListener('click', event => {
    const button = event.target.closest('button[data-action]');
    if (button && !button.disabled) command(button.dataset.action, button.dataset.mac);
  });
  refresh();
})();
