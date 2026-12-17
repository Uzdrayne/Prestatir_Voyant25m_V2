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
    dissolve: 'Lib\u00e9ration du groupe', 'series-prepare': 'Pr\u00e9paration de la s\u00e9ance',
    'series-start': 'D\u00e9part synchronis\u00e9',
    'series-skip-reload': 'Passage du rechargement',
    'series-stop': 'Arr\u00eat de la partie',
    'series-recover': 'Récupération du groupe',
    'series-cancel': 'Retour à l\u2019attente'
  };
  let status = null;
  let link = null;
  let connectionState = 'connecting';
  let connectionReason = '';
  let lastReport = null;
  const errorElement = document.getElementById('action-error');

  function showError(text) {
    errorElement.hidden = !text;
    errorElement.textContent = text;
  }

  function validGroupConfig(config) {
    if (config === undefined) return true;
    return config && ['enabled', 'canCreateGroup', 'canBeLeader', 'canBeFollower', 'synchronized']
      .every(key => typeof config[key] === 'boolean')
      && (!config.canCreateGroup || (config.enabled && config.canBeLeader))
      && Number.isSafeInteger(config.maxPeers) && config.maxPeers > 0
      && Number.isSafeInteger(config.maxDevices) && config.maxDevices >= 2
      && config.maxDevices - 1 <= config.maxPeers;
  }

  function validOperation(operation, maxDevices) {
    return operation && Number.isInteger(operation.requestId) && operation.requestId >= 0 && operation.requestId <= 0xffffffff
      && Object.hasOwn(actions, operation.action) && typeof operation.running === 'boolean'
      && (operation.scheduled === undefined || typeof operation.scheduled === 'boolean')
      && (operation.recoveryPairing === undefined || typeof operation.recoveryPairing === 'boolean')
      && Number.isInteger(operation.startAtMs) && operation.startAtMs >= 0 && operation.startAtMs <= 0xffffffff
      && Object.hasOwn(results, operation.result) && Array.isArray(operation.targets) && operation.targets.length <= maxDevices
      && (operation.rollbackAttempted === undefined || typeof operation.rollbackAttempted === 'boolean')
      && (operation.rollingBack === undefined || typeof operation.rollingBack === 'boolean')
      && (operation.rollbackComplete === undefined || typeof operation.rollbackComplete === 'boolean')
      && operation.targets.every(target => target && typeof target.mac === 'string' && macPattern.test(target.mac)
        && ['pending', 'confirmed', 'rejected', 'unconfirmed'].includes(target.confirmation)
        && Object.hasOwn(results, target.result)
        && (operation.rollbackAttempted !== true || (typeof target.rollbackRequired === 'boolean'
          && ['pending', 'confirmed', 'rejected', 'unconfirmed'].includes(target.rollbackConfirmation)
          && Object.hasOwn(results, target.rollbackResult))));
  }

  function operationSummary(operation) {
    if (operation.action === 'series-recover') {
      if (operation.running) return operation.recoveryPairing
        ? 'arrêt et réappairage en cours...' : 'confirmations d’arrêt en cours...';
      return operation.result === 'ok'
        ? 'groupe récupéré ; aucune partie relancée'
        : 'récupération non confirmée (' + results[operation.result] + ') ; reprise bloquée';
    }
    if (operation.scheduled && operation.rollbackAttempted) {
      if (operation.rollingBack) return 'action échouée ; arrêt de récupération immédiat en cours...';
      return operation.rollbackComplete
        ? 'action échouée (' + results[operation.result] + '), arrêt de récupération confirmé'
        : 'action échouée ; arrêt de récupération NON CONFIRMÉ';
    }
    if (operation.scheduled && operation.running) return 'action synchronisée programmée à +0,5 s ; confirmations en cours';
    if (operation.action === 'series-prepare') {
      if (operation.rollingBack) return 'préparation incomplète ; annulation en cours...';
      if (operation.rollbackAttempted) {
        return operation.rollbackComplete
          ? 'préparation échouée (' + results[operation.result] + '), annulation confirmée'
          : 'préparation échouée, annulation non confirmée';
      }
      if (operation.running) return 'confirmations de préparation en cours...';
      if (operation.result === 'ok') return 'préparée ; la séance n’a pas démarré';
    }
    if (operation.action === 'series-start') {
      if (operation.rollingBack) return 'd\u00e9part partiel ; annulation en cours...';
      if (operation.rollbackAttempted) {
        return operation.rollbackComplete
          ? 'd\u00e9part \u00e9chou\u00e9 (' + results[operation.result] + '), annulation confirm\u00e9e'
          : 'd\u00e9part \u00e9chou\u00e9, annulation non confirm\u00e9e';
      }
      if (operation.running) return 'confirmations de d\u00e9part en cours...';
      if (operation.result === 'ok') return 'd\u00e9part programm\u00e9 ; attente de l\u2019\u00e9ch\u00e9ance';
    }
    if (operation.action === 'series-skip-reload') {
      if (operation.running) return 'confirmations du passage en cours...';
      if (operation.result === 'ok') return 'rechargement pass\u00e9 sur tous les voyants';
      return 'passage non confirm\u00e9 sur tous les voyants';
    }
    if (operation.action === 'series-stop') {
      if (operation.running) return 'confirmations de l\u2019arr\u00eat en cours...';
      if (operation.result === 'ok') return 'arr\u00eat confirm\u00e9 sur tous les voyants';
      return 'arr\u00eat non confirm\u00e9 sur tous les voyants';
    }
    if (operation.action === 'series-cancel') {
      if (operation.running) return 'confirmations du retour à l\u2019attente en cours...';
      return operation.result === 'ok'
        ? 'voyants ramenés à l\u2019affichage d\u2019attente'
        : 'retour à l\u2019attente non confirmé sur tous les voyants';
    }
    return operation.running ? 'confirmations en cours...'
      : operation.result === 'ok' ? 'terminée' : results[operation.result];
  }

  function validate(value) {
    const mac = text => typeof text === 'string' && macPattern.test(text);
    const unsigned = number => Number.isInteger(number) && number >= 0 && number <= 0xffffffff;
    if (!value || typeof value.ap !== 'string' || typeof value.discoveryReady !== 'boolean'
        || !mac(value.self) || !mac(value.owner) || !roles.includes(value.role)
        || !unsigned(value.groupId) || !unsigned(value.bootId) || typeof value.green !== 'boolean'
        || typeof value.busy !== 'boolean' || !unsigned(value.droppedEvents)
        || !value.series || !unsigned(value.series.sessionId) || !unsigned(value.series.startAtMs)
        || !['idle', 'scheduled', 'reloading', 'red', 'green', 'finished'].includes(value.series.phase)
        || !unsigned(value.series.remainingMs) || !unsigned(value.series.reloadMs)
        || !unsigned(value.series.redMs) || !unsigned(value.series.greenMs)
        || !Number.isInteger(value.series.repetitions) || value.series.repetitions < 1
        || !Number.isInteger(value.series.repetition) || value.series.repetition < 0
        || typeof value.series.preparedConfirmed !== 'boolean'
        || typeof value.series.uncertain !== 'boolean'
        || (value.series.recoveryAvailable !== undefined && typeof value.series.recoveryAvailable !== 'boolean')
        || !['idle', 'prepared', 'scheduled', 'running', 'finished'].includes(value.series.state)
        || !validGroupConfig(value.groupConfig)
        || !Array.isArray(value.devices) || value.devices.length > (value.groupConfig?.maxPeers ?? 16)
        || !value.devices.every(device => device && mac(device.mac) && unsigned(device.ageMs)
          && typeof device.compatible === 'boolean' && roles.includes(device.role))
        || !Array.isArray(value.members) || value.members.length >= (value.groupConfig?.maxDevices ?? 5)
        || !value.members.every(member => member && mac(member.mac)
          && typeof member.paired === 'boolean' && typeof member.reachable === 'boolean'
          && typeof member.clockReady === 'boolean')
        || !validBattery(value.battery)
        || !validSettings(value.settings)
        || !value.devices.every(device => validBattery(device.battery)
          && (device.name === undefined || typeof device.name === 'string'))
        || !value.members.every(member => validBattery(member.battery))
        || !validOperation(value.operation, value.groupConfig?.maxDevices ?? 5)) {
      throw new Error('R\u00e9ponse de diagnostic invalide');
    }
    return value;
  }

  function validSettings(settings) {
    if (settings === undefined) return true;
    const percent = value => Number.isInteger(value) && value >= 10 && value <= 100;
    return Boolean(settings) && typeof settings.name === 'string' && settings.name.length <= 60
      && percent(settings.redPercent) && percent(settings.greenPercent)
      && Number.isInteger(settings.revision) && settings.revision >= 0
      && typeof settings.saveFailed === 'boolean' && typeof settings.firmware === 'string';
  }

  function validBattery(battery) {
    if (battery === undefined || battery === null) return true;
    const measured = ['normal', 'low', 'shutdown'].includes(battery.state);
    return ['disabled', 'measuring', 'normal', 'low', 'shutdown', 'fault'].includes(battery.state)
      && Number.isInteger(battery.ageMs) && battery.ageMs >= 0 && battery.ageMs <= 0xffffffff
      && (measured
        ? Number.isInteger(battery.millivolts) && battery.millivolts > 0 && battery.millivolts <= 4400
          && Number.isInteger(battery.percent) && battery.percent >= 0 && battery.percent <= 100
        : battery.millivolts === null && battery.percent === null);
  }

  function batteryText(battery) {
    if (!battery) return 'Batterie inconnue';
    const label = {
      disabled: 'Batterie non mesurée', measuring: 'Mesure batterie en cours',
      fault: 'Mesure batterie invalide'
    }[battery.state];
    const text = label || 'Batterie ≈ ' + battery.percent + ' % · '
      + (battery.millivolts / 1000).toFixed(2) + ' V'
      + (battery.state === 'shutdown' ? ' · extinction annoncée' : battery.state === 'low' ? ' · tension basse' : '');
    return text + (battery.ageMs >= 3000 ? ' (dernière annonce périmée)' : '');
  }

  const powerReady = battery => !battery || ['disabled', 'normal'].includes(battery.state);

  // Valeur affichable d'une batterie : pourcentage estimé, niveau et péremption.
  function batteryInfo(battery) {
    const measured = Boolean(battery) && ['normal', 'low', 'shutdown'].includes(battery.state);
    return {
      measured,
      percent: measured ? battery.percent : null,
      text: measured ? battery.percent + ' %' : '—',
      level: !measured ? 'unknown' : battery.state !== 'normal' || battery.percent <= 20 ? 'low' : 'ok',
      stale: Boolean(battery) && battery.ageMs >= 3000
    };
  }
  const shortId = mac => mac.replaceAll(':', '').slice(-6);

  // Nom personnalisé d'un voyant (le sien, ou celui annoncé par radio), vide s'il n'en a pas.
  function customName(mac) {
    if (!status) return '';
    if (mac === status.self) return status.settings ? status.settings.name : '';
    const device = status.devices.find(item => item.mac === mac);
    return device && device.name ? device.name : '';
  }
  const label = mac => customName(mac) || shortId(mac);

  function memberName(mac) {
    if (status) {
      if (mac === status.self) return status.role === 'leader' ? 'Maître' : 'Ce voyant';
      if (status.role === 'follower' && mac === status.owner) return 'Maître';
      const index = status.members.findIndex(member => member.mac === mac);
      if (index >= 0) return 'Voyant ' + (index + 2);
    }
    return 'Voyant ' + shortId(mac);
  }

  function renderBattery(online) {
    document.getElementById('battery-state').textContent = online ? batteryText(status.battery) : 'Batterie inconnue : liaison interrompue';
    const warnings = [];
    if (online) {
      const entries = [{mac: status.self, battery: status.battery}, ...status.members];
      for (const entry of entries) {
        const battery = entry.battery;
        if (!battery || !['low', 'shutdown', 'fault'].includes(battery.state)) continue;
        warnings.push((entry.mac === status.self ? 'Ce voyant' : window.prestatir.name(entry.mac)) + ' : '
          + (battery.state === 'shutdown'
            ? 'batterie critique, arrêt local et mise en veille annoncés. Les autres voyants continuent.'
            : battery.state === 'low' ? 'tension basse, confirmation avant extinction en cours.'
            : 'mesure batterie invalide, nouvelle préparation bloquée.')
          + (battery.ageMs >= 3000 ? ' Dernière annonce périmée.' : ''));
      }
      if (status.role === 'leader' && status.battery && status.battery.state === 'shutdown') {
        warnings.push('Le Wi-Fi du maître va disparaître. Les autres voyants poursuivent leur calendrier local.');
      }
    }
    const warning = document.getElementById('battery-warning');
    warning.textContent = warnings.join(' ');
    warning.hidden = warnings.length === 0;
  }

  function renderCommon() {
    const linkPill = document.getElementById('link-pill');
    const connection = document.getElementById('connection');
    const operationState = document.getElementById('operation-state');
    const targets = document.getElementById('operation-targets');
    const linkOnline = connectionState === 'online' && status;
    document.getElementById('drops').textContent = linkOnline
      ? 'Débordements de la file locale : ' + status.droppedEvents
      : 'Compteur de débordements indisponible.';
    renderBattery(linkOnline);
    linkPill.dataset.state = linkOnline ? 'ok'
      : connectionState === 'unavailable' ? 'error' : 'warn';
    linkPill.textContent = linkOnline ? 'Connecté'
      : connectionState === 'unavailable' ? 'Indisponible'
      : connectionState === 'reconnecting' ? 'Reconnexion…' : 'Connexion…';
    document.getElementById('access-point').textContent = status ? status.ap : 'Identification non confirm\u00e9e';
    connection.dataset.state = status && connectionState === 'online' && status.discoveryReady ? 'connected' : 'error';
    connection.textContent = connectionState === 'online' && status
      ? status.discoveryReady ? 'WebSocket connect\u00e9 \u2014 \u00e9tat du voyant re\u00e7u' : 'WebSocket connect\u00e9, radio indisponible'
      : connectionState === 'unavailable' ? 'Communication indisponible. Voir le diagnostic ci-dessous.'
      : connectionState === 'connecting' ? 'Connexion WebSocket et synchronisation de l\u2019interface...'
      : 'Liaison interrompue, reconnexion automatique...' + (connectionReason === 'heartbeat-timeout' ? ' (heartbeat absent)' : '');
    targets.replaceChildren();
    if (!status) {
      operationState.textContent = 'R\u00e9sultat inconnu : connexion interrompue.';
    } else {
      const operation = lastReport && lastReport.operation
        && lastReport.operation.requestId !== status.operation.requestId
        ? lastReport.operation : status.operation;
      document.getElementById('report-title').textContent = lastReport
        ? 'R\u00e9sultat de votre derni\u00e8re demande' : 'Derni\u00e8re commande sur ce voyant';
      operationState.textContent = lastReport && lastReport.phase === 'unknown' ? 'R\u00e9sultat inconnu. Ne pas supposer que la commande a \u00e9chou\u00e9.'
        : lastReport && lastReport.phase === 'rejected' ? 'Demande refus\u00e9e : ' + errorText(lastReport.error)
        : link && link.pending ? 'Demande envoy\u00e9e, confirmation en attente...'
        : !operation.requestId ? 'Aucune commande connue.'
        : actions[operation.action] + ' : ' + operationSummary(operation);
      operationState.dataset.state = lastReport && ['unknown', 'rejected'].includes(lastReport.phase)
        || operation.result !== 'ok' ? 'error' : '';
      const targetsToShow = (targets.dataset.actionFilter && targets.dataset.actionFilter !== operation.action)
        || (lastReport && ['unknown', 'rejected', 'accepted'].includes(lastReport.phase)) ? [] : operation.targets;
      for (const target of targetsToShow) {
        const item = document.createElement('li');
        const label = {pending: 'En attente', confirmed: 'Confirm\u00e9', rejected: 'Refus\u00e9', unconfirmed: 'NON CONFIRM\u00c9'};
        const preparation = label[target.confirmation]
          + (target.result !== 'ok' ? ' (' + results[target.result] + ')' : '');
        const rollback = operation.rollbackAttempted
          ? target.rollbackRequired
            ? label[target.rollbackConfirmation]
              + (target.rollbackResult !== 'ok' ? ' (' + results[target.rollbackResult] + ')' : '')
            : 'non nécessaire'
          : '';
        item.textContent = (target.mac === status.self ? 'Ce voyant' : window.prestatir.name(target.mac))
          + ' : ' + (({
            'series-start': 'départ ',
            'series-skip-reload': 'passage ',
            'series-stop': 'arrêt ',
            'series-prepare': 'préparation '
          })[operation.action] || actions[operation.action] + ' : ') + preparation
          + (operation.rollbackAttempted ? ' ; annulation ' + rollback : '');
        item.className = target.confirmation === 'unconfirmed' || target.confirmation === 'rejected'
          || (target.rollbackRequired && target.rollbackConfirmation !== 'confirmed') ? 'error-text' : '';
        targets.append(item);
      }
    }
    document.dispatchEvent(new CustomEvent('prestatir-update'));
  }

  function errorText(code) {
    return ({
      busy: 'une commande est d\u00e9j\u00e0 en cours', 'radio-unavailable': 'radio indisponible',
      unknown: 'r\u00e9sultat oubli\u00e9 par le serveur', stale: 'num\u00e9ro de commande p\u00e9rim\u00e9',
      conflict: 'num\u00e9ro d\u00e9j\u00e0 utilis\u00e9 pour une autre commande',
      restarted: 'le voyant a chang\u00e9 ou red\u00e9marr\u00e9 ; les anciennes commandes ne sont plus confirm\u00e9es',
      'confirmation-timeout': 'confirmation trop lente, interrogation du journal apr\u00e8s reconnexion',
      'invalid-message': 'message WebSocket invalide', 'invalid-command': 'commande invalide',
      'session-replaced': 'session ouverte dans un autre onglet. Fermer cet onglet ou recharger pour reprendre la main',
      'queue-full': 'file de commandes satur\u00e9e', 'journal-full': 'trop de sessions actives',
      'invalid-settings': 'r\u00e9glages refus\u00e9s par le voyant',
      'session-storage-unavailable': 'Stockage de session indisponible. Vérifiez le navigateur puis rechargez la page.',
      'series-active': 'r\u00e9glages impossibles pendant une partie'
    })[code] || code;
  }

  function command(action, mac, config) {
    if (!window.prestatir.canCommand(action)) return;
    showError('');
    try {
      link.command(action, {...(mac ? {mac} : {}), ...(config ? {config} : {})});
      lastReport = null;
    } catch (error) {
      if (error.message === 'session-storage-unavailable') {
        showError('Commande non envoyée. ' + errorText(error.message));
        return;
      }
      lastReport = null;
      showError('Envoi non confirm\u00e9 (' + error.message + '). L\u2019ordre a pu \u00eatre appliqu\u00e9 : v\u00e9rifier la derni\u00e8re commande.');
    }
    renderCommon();
  }

  // Une série terminée garde les voyants en rouge ; quitter l'écran de jeu les ramène à l'attente.
  // Seule une page ouverte alors que la série était déjà terminée le demande : une page déjà ouverte
  // (autre onglet, autre appareil) ne doit pas effacer l'écran « Terminé » d'une partie qui se finit.
  // Une seule demande, et seulement si tous les voyants sont joignables.
  let standbyRequested = false;
  let openedFinished = null;
  function returnToStandby() {
    if (!status || status.role !== 'leader') return false;
    if (openedFinished === null) openedFinished = status.series.state === 'finished';
    if (status.series.state !== 'finished') {
      standbyRequested = false;
      openedFinished = false;
      return false;
    }
    if (!openedFinished || standbyRequested || status.series.uncertain || status.busy
        || !status.members.every(member => member.paired && member.reachable)
        || !window.prestatir.canCommand('series-cancel')) return false;
    standbyRequested = true;
    command('series-cancel');
    return true;
  }

  function sendSettings(fields) {
    if (!link || !link.ready) return false;
    try {
      link.sendProductMessage('settings', fields);
      return true;
    } catch (error) {
      showError('Envoi des r\u00e9glages non confirm\u00e9 (' + error.message + ').');
      return false;
    }
  }

  window.prestatir = {
    get status() { return status; },
    command,
    returnToStandby,
    sendSettings,
    batteryText,
    batteryInfo,
    shortId,
    customName,
    label,
    canCommand: action => Boolean(status && status.discoveryReady && !status.busy
      && status.groupConfig?.enabled !== false
      && (action !== 'create' || status.groupConfig?.canCreateGroup !== false)
      && (['series-stop', 'series-recover', 'series-cancel', 'unpair', 'dissolve', 'green-off'].includes(action) || powerReady(status.battery))
      && (!['series-prepare', 'series-start', 'series-skip-reload'].includes(action)
        || status.members.every(member => powerReady(member.battery)))
      && (!status.series.uncertain || action === 'series-stop' || action === 'series-recover')
      && link && link.ready && !link.pending),
    name: memberName
  };
  document.addEventListener('click', event => {
    const button = event.target.closest('button[data-action]');
    if (button && !button.disabled) command(button.dataset.action, button.dataset.mac);
  });
  document.addEventListener('visibilitychange', () => {
    if (document.visibilityState === 'visible' && link) link.reconnect();
  });
  try {
    link = new window.ControlConnection(
      (location.protocol === 'https:' ? 'wss://' : 'ws://') + location.host + '/ws',
      {
        onState: value => { status = value ? validate(value) : null; renderCommon(); },
        onProductMessage: detail => {
          if (detail.type !== 'settings-result') return false;
          if (!Number.isInteger(detail.seq) || detail.seq <= 0 || detail.seq > 0xffffffff
              || typeof detail.error !== 'string') throw new Error('invalid-settings-result');
          document.dispatchEvent(new CustomEvent('settings-result', {detail}));
          return true;
        },
        onConnection: (state, reason = '') => { connectionState = state; connectionReason = reason; renderCommon(); },
        onWarning: code => {
          if (code === 'restarted') lastReport = null;
          showError(errorText(code));
        },
        validateReport: report => {
          if ((report.operation && !validOperation(report.operation, status?.groupConfig?.maxDevices ?? (status ? 5 : Infinity)))
              || (report.phase === 'completed' && (!report.operation || report.operation.running
                || report.operation.requestId !== report.requestId))) throw new Error('invalid-command-report');
        },
        onReport: report => {
          lastReport = report;
          if (report.phase === 'unknown') showError(errorText(report.error) + '. Aucun ordre ne sera r\u00e9p\u00e9t\u00e9 automatiquement.');
          renderCommon();
        }
      }
    );
    link.start();
  } catch (error) {
    connectionState = 'unavailable';
    showError('Communication indisponible : ' + error.message + '. V\u00e9rifier WebSocket et le stockage de session du navigateur.');
    renderCommon();
  }
})();
