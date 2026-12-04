(() => {
  'use strict';
  const api = window.prestatir;
  const $ = id => document.getElementById(id);
  const stopDialog = $('stop-confirmation');
  const restartDialog = $('restart-confirmation');
  const recoveryDialog = $('recovery-confirmation');
  let timerBaseMs = 0;
  let timerReceivedAt = 0;
  let returningAfterPreparationCancel = false;
  let preparationCancelRequested = false;

  function startReady(status) {
    return Boolean(status && status.discoveryReady && status.role === 'leader' && !status.busy
      && status.series && !status.series.uncertain && status.series.state === 'prepared'
      && status.series.preparedConfirmed
      && api.canCommand('series-start')
      && status.members.every(member => member.paired && member.reachable && member.clockReady));
  }
  function membersReachable(status) {
    return status.members.every(member => member.paired && member.reachable);
  }
  function skipReady(status) {
    return Boolean(status && status.discoveryReady && status.role === 'leader' && !status.busy
      && status.series && !status.series.uncertain && status.series.state === 'running'
      && status.series.phase === 'reloading' && membersReachable(status)
      && status.series.remainingMs > 500 && status.members.every(member => member.clockReady)
      && api.canCommand('series-skip-reload'));
  }
  function stopReady(status) {
    return Boolean(status && status.discoveryReady && status.role === 'leader' && !status.busy
      && status.series && (['scheduled', 'running'].includes(status.series.state)
        || status.series.uncertain) && api.canCommand('series-stop'));
  }
  function restartReady(status) {
    return Boolean(status && status.discoveryReady && status.role === 'leader' && !status.busy
      && status.series && status.series.state === 'finished' && !status.series.uncertain
      && status.members.every(member => member.paired && member.reachable && member.clockReady)
      && api.canCommand('series-prepare'));
  }
  function recoveryReady(status) {
    return Boolean(status && status.discoveryReady && status.role === 'leader' && !status.busy
      && status.series.recoveryAvailable && api.canCommand('series-recover'));
  }
  function formatTime(ms) {
    const totalSeconds = Math.ceil(Math.max(0, ms) / 1000);
    return String(Math.floor(totalSeconds / 60)).padStart(2, '0')
      + ':' + String(totalSeconds % 60).padStart(2, '0');
  }
  function phaseLabel(phase) {
    return ({
      idle: 'En attente',
      scheduled: 'Départ synchronisé',
      reloading: 'Rechargement',
      red: 'Phase rouge',
      green: 'Phase verte',
      finished: 'Partie terminée'
    })[phase] || 'État inconnu';
  }
  function readinessText(status) {
    if (!status) return 'Connexion au voyant en cours…';
    if (!status.discoveryReady) return 'Radio indisponible : la disponibilité du groupe est inconnue.';
    if (status.role === 'follower') return 'Ce voyant est piloté par le maître. Revenez au maître pour suivre la partie.';
    if (status.role !== 'leader') return 'Aucun groupe maître actif.';
    if (status.series.uncertain) return status.series.recoveryAvailable
      ? 'État incertain : vérifiez physiquement tous les voyants, puis utilisez Stop ou « Récupérer le groupe ». Aucun départ n’est autorisé.'
      : 'État incertain : Stop reste disponible. La récupération exige que tous les voyants soient joignables et libres ou encore dans ce groupe. Vérifiez physiquement les voyants.';
    if (status.busy) return 'Une commande est en cours. Attendez sa confirmation.';
    if (status.series.recoveryAvailable) return 'L’appartenance d’un voyant doit être rétablie. Vérifiez les voyants puis utilisez « Récupérer le groupe » ; la séance ne sera pas reprise.';
    if (status.series.state === 'prepared') {
      if (!status.series.preparedConfirmed) return 'La préparation attend encore les confirmations des voyants.';
      const unpaired = status.members.find(member => !member.paired);
      if (unpaired) return api.name(unpaired.mac) + ' n’est plus appairé.';
      const unreachable = status.members.find(member => !member.reachable);
      if (unreachable) return api.name(unreachable.mac) + ' est injoignable ; le départ est bloqué.';
      const unsynchronized = status.members.find(member => !member.clockReady);
      if (unsynchronized) return 'Synchronisation de ' + api.name(unsynchronized.mac) + ' à vérifier.';
      return 'La partie est préparée. Aucun compte à rebours n’a démarré.';
    }
    if (status.series.state === 'scheduled') return 'Départ programmé ; le rechargement n’a pas encore commencé.';
    if (status.series.state === 'running') {
      if (status.series.phase === 'reloading' && !membersReachable(status)) {
        return 'Passage bloqué : un voyant est injoignable. Chaque voyant conserve son calendrier initial.';
      }
      return 'La partie est en cours.';
    }
    if (status.series.state === 'finished') {
      const unpaired = status.members.find(member => !member.paired);
      if (unpaired) return api.name(unpaired.mac) + ' n’est plus appairé ; Recommencer est bloqué.';
      const unreachable = status.members.find(member => !member.reachable);
      if (unreachable) return api.name(unreachable.mac) + ' est injoignable ; Recommencer est bloqué.';
      const unsynchronized = status.members.find(member => !member.clockReady);
      if (unsynchronized) return 'Synchronisation de ' + api.name(unsynchronized.mac) + ' à vérifier avant de recommencer.';
      return 'La partie est terminée. Recommencer re-préparera cette discipline sans la lancer.';
    }
    return 'Aucune partie préparée. Revenez à la sélection des disciplines.';
  }
  function phaseDescription(series) {
    switch (series.state) {
      case 'prepared':
        if (!series.preparedConfirmed) return 'En attente des confirmations de préparation ; aucun compte à rebours ne tourne.';
        return 'Rechargement prévu : ' + formatTime(series.reloadMs * 1.0)
          + '. En attente du clic « Lancer la partie » ; le compte à rebours est arrêté.';
      case 'scheduled':
        return 'Synchronisation du départ. Le rechargement commencera à l’échéance.';
      case 'running':
        if (series.phase === 'reloading') return 'Le rechargement est en cours.';
        if (series.phase === 'red' || series.phase === 'green') {
          return 'Répétition ' + series.repetition + ' sur ' + series.repetitions + '.';
        }
        return 'La partie est en cours.';
      case 'finished':
        return 'Toutes les répétitions sont terminées.';
      default:
        return 'La partie n’est pas préparée.';
    }
  }
  function timerText(status) {
    const series = status.series;
    if (series.state === 'prepared') return 'En attente';
    if (series.state !== 'scheduled' && series.state !== 'running') return '--:--';
    const elapsed = Math.max(0, performance.now() - timerReceivedAt);
    return formatTime(Math.max(0, timerBaseMs - elapsed));
  }
  function targetLabel(status, member) {
    const state = !member.paired ? 'non appairé'
      : !member.reachable ? 'liaison non confirmée'
      : member.battery && !['disabled', 'normal'].includes(member.battery.state) ? 'alimentation à vérifier'
      : !member.clockReady ? 'horloge à vérifier'
      : 'prêt';
    return api.name(member.mac) + ' — ' + state;
  }
  function renderTargets(status) {
    const list = $('game-members');
    list.replaceChildren();
    const master = document.createElement('li');
    master.className = 'card';
    master.textContent = 'Ce voyant — maître'
      + (status.discoveryReady ? ' · joignable' : ' · radio indisponible')
      + ' · ' + api.batteryText(status.battery);
    list.append(master);
    for (const member of status.members) {
      const item = document.createElement('li');
      item.className = 'card';
      item.textContent = targetLabel(status, member) + ' · ' + api.batteryText(member.battery);
      list.append(item);
    }
  }
  function operationMessage(status) {
    const operation = status.operation;
    if (operation.action === 'series-recover') {
      if (operation.running) return operation.recoveryPairing
        ? 'Arrêt des voyants et réappairage en cours…' : 'Confirmation de l’arrêt de tous les voyants en cours…';
      return operation.result === 'ok'
        ? 'Groupe récupéré. Attendez la synchronisation des horloges, puis préparez une nouvelle partie. Aucun départ automatique.'
        : 'Récupération non confirmée : reprise bloquée. Vérifiez tous les voyants, utilisez Stop si nécessaire et réessayez.';
    }
    if (operation.scheduled && operation.rollbackAttempted) {
      const missing = operation.targets.filter(target => target.confirmation !== 'confirmed')
        .map(target => api.name(target.mac)).join(', ');
      const reason = missing ? 'Action non confirmée : ' + missing + '. ' : 'Action synchronisée impossible. ';
      return reason + (operation.rollingBack ? 'Arrêt de récupération immédiat en cours…'
        : operation.rollbackComplete ? 'Arrêt de récupération confirmé. Préparez à nouveau la partie.'
        : 'Arrêt non confirmé ; nouveau départ bloqué. Vérifiez les voyants et retentez Stop.');
    }
    if (operation.scheduled && operation.running) {
      return operation.action === 'series-skip-reload' ? 'Passage au rouge programmé à +0,5 s ; confirmations en cours…'
        : operation.action === 'series-stop' ? 'Arrêt synchronisé programmé à +0,5 s ; confirmations en cours…'
        : 'Départ synchronisé programmé à +0,5 s ; confirmations en cours…';
    }
    if (operation.action === 'series-start') {
      if (operation.running) return operation.rollingBack
        ? 'Annulation des départs en cours…' : 'En attente des confirmations de départ…';
      if (operation.rollbackAttempted) return operation.rollbackComplete
        ? 'Départ échoué ; annulation confirmée. Préparez à nouveau la partie.'
        : 'Départ échoué ; annulation non confirmée.';
    }
    if (operation.action === 'series-skip-reload') {
      if (operation.running) return 'En attente des confirmations du passage du rechargement…';
      if (operation.result === 'ok') return 'Passage du rechargement confirmé sur tous les voyants.';
      return 'Passage non confirmé ; arrêtez la partie et vérifiez les voyants.';
    }
    if (operation.action === 'series-stop') {
      if (operation.running) return 'En attente des confirmations d’arrêt…';
      if (operation.result === 'ok') return 'Arrêt confirmé sur tous les voyants.';
      if (operation.targets.some(target => target.confirmation === 'unconfirmed')) {
        return 'Arrêt incomplet : la commande sera retentée au retour des voyants joignables.';
      }
      return 'Arrêt refusé par au moins un voyant : retentez Stop et vérifiez physiquement les voyants.';
    }
    return '';
  }
  function canCancelPreparedSession(status) {
    return status.series.state === 'prepared'
      || (status.series.state === 'idle' && status.series.uncertain
        && status.operation.action === 'series-stop');
  }
  function backNavigationBlocked(status) {
    return !status || status.busy
      || ['scheduled', 'running'].includes(status.series.state)
      || (canCancelPreparedSession(status)
        ? !api.canCommand('series-stop') : status.series.uncertain);
  }
  function advanceBackNavigation(status) {
    if (!returningAfterPreparationCancel) return '';
    if (['idle', 'finished'].includes(status.series.state)
        && !status.series.uncertain && !status.busy) {
      window.location.assign('/session.html');
      return '';
    }
    if (!preparationCancelRequested && canCancelPreparedSession(status)
        && !status.busy && api.canCommand('series-stop')) {
      preparationCancelRequested = true;
      api.command('series-stop');
      return 'Annulation de la préparation en cours…';
    }
    const operation = status.operation;
    if (preparationCancelRequested && !status.busy && operation.action === 'series-stop'
        && !operation.running && operation.result !== 'ok') {
      returningAfterPreparationCancel = false;
      preparationCancelRequested = false;
      return '';
    }
    if (status.busy || !api.canCommand('series-stop')) {
      return 'La préparation ne peut pas encore être annulée. Vérifiez la connexion et réessayez.';
    }
    return operation.action === 'series-stop' && operation.running
      ? '' : 'Annulation de la préparation en cours…';
  }
  function render() {
    const status = api.status;
    const backLink = $('game-back-link');
    const backBlocked = backNavigationBlocked(status);
    backLink.setAttribute('aria-disabled', String(backBlocked));
    backLink.setAttribute('tabindex', backBlocked ? '-1' : '0');
    if (backBlocked) backLink.removeAttribute('href');
    else backLink.setAttribute('href', '/session.html');
    if (!status) {
      $('group-readiness').textContent = readinessText(null);
      $('start-game').disabled = true;
      $('skip-reload').disabled = true;
      $('stop-game').disabled = true;
      $('restart-game').disabled = true;
      $('recover-group').disabled = true;
      return;
    }

    timerBaseMs = status.series.remainingMs;
    timerReceivedAt = performance.now();
    $('group-readiness').textContent = readinessText(status);
    $('game-phase').textContent = phaseLabel(status.series.phase);
    $('game-timer').textContent = timerText(status);
    $('game-detail').textContent = phaseDescription(status.series);
    $('game-warning').hidden = !status.series.uncertain;
    $('game-warning').textContent = !status.series.uncertain ? ''
      : status.operation.action === 'series-recover'
        ? status.operation.running
          ? 'Récupération en cours : aucun nouveau départ n’est autorisé.'
          : 'Récupération non confirmée : un voyant peut encore poursuivre sa série. Vérifiez tous les voyants ; la reprise reste bloquée.'
        : status.operation.action === 'series-stop'
        ? status.operation.targets.some(target => target.confirmation === 'unconfirmed')
          ? 'Arrêt non confirmé : un voyant peut encore poursuivre sa série. Le redémarrage reste bloqué ; le Stop sera retenté au retour du voyant.'
          : 'Arrêt non confirmé : un voyant peut encore poursuivre sa série. Le redémarrage reste bloqué ; retentez l’arrêt et vérifiez physiquement les voyants.'
        : status.operation.action === 'series-skip-reload'
          ? 'Passage non confirmé : les voyants peuvent suivre des calendriers différents. Arrêtez la partie et vérifiez les voyants.'
          : 'Annulation non confirmée : un voyant peut démarrer seul. Arrêtez les essais et vérifiez les voyants.';
    $('game-status').textContent = operationMessage(status);
    $('start-game').disabled = !startReady(status) || !api.canCommand();
    const showStart = status.series.state === 'prepared';
    const showSkip = status.series.state === 'running' && status.series.phase === 'reloading';
    const showStop = status.role === 'leader'
      && (['scheduled', 'running'].includes(status.series.state) || status.series.uncertain);
    const showRestart = status.series.state === 'finished' && !status.series.uncertain;
    const showRecovery = status.role === 'leader'
      && (status.series.uncertain || status.series.recoveryAvailable);
    $('start-game').hidden = !showStart;
    $('skip-reload').hidden = !showSkip;
    $('skip-reload').disabled = !skipReady(status);
    $('stop-game').hidden = !showStop;
    $('stop-game').disabled = !stopReady(status);
    $('restart-game').hidden = !showRestart;
    $('restart-game').disabled = !restartReady(status);
    $('recover-group').hidden = !showRecovery;
    $('recover-group').disabled = !recoveryReady(status);
    $('select-discipline').hidden = status.series.state !== 'idle' || status.series.uncertain;
    $('game-actions').hidden = !(showStart || showSkip || showStop || showRestart || showRecovery);
    if (status.series.state === 'running' && status.series.phase === 'reloading'
        && !membersReachable(status)) {
      $('game-status').textContent = 'Passer le rechargement est bloqué tant qu’un voyant est injoignable.';
    }
    const backStatus = advanceBackNavigation(status);
    $('game-back-link').textContent = returningAfterPreparationCancel
      ? 'Annulation de la préparation…'
      : canCancelPreparedSession(status)
        ? status.series.uncertain
          ? 'Réessayer l’annulation et revenir au choix de la discipline'
          : 'Annuler la préparation et revenir au choix de la discipline'
        : '← Retour au choix de la discipline';
    if (backStatus) $('game-status').textContent = backStatus;
    renderTargets(status);
  }
  function updateTimer() {
    const status = api.status;
    if (status) $('game-timer').textContent = timerText(status);
  }
  function openStopConfirmation() {
    const status = api.status;
    if (!stopReady(status)) return;
    $('stop-explanation').textContent = status.series.uncertain
      ? 'L’arrêt sera retenté immédiatement. Les confirmations manquantes bloqueront le redémarrage.'
      : 'L’arrêt sera programmé au même instant sur les voyants, à +0,5 seconde. '
        + 'En cas d’échec, un arrêt immédiat sera tenté ; les confirmations manquantes bloqueront le redémarrage.';
    $('stop-targets').textContent = 'Voyants concernés : ce voyant'
      + status.members.map(member => ', ' + api.name(member.mac)).join('') + '.';
    stopDialog.showModal();
  }
  function openRestartConfirmation() {
    if (!restartReady(api.status)) return;
    $('restart-explanation').textContent = 'La même discipline sera re-préparée sur les voyants. '
      + 'La partie ne démarrera pas : un nouveau clic sur « Lancer la partie » sera nécessaire.';
    restartDialog.showModal();
  }

  $('start-game').addEventListener('click', () => {
    const status = api.status;
    if (!startReady(status) || !api.canCommand()) {
      render();
      return;
    }
    api.command('series-start');
  });
  $('skip-reload').addEventListener('click', () => {
    if (!skipReady(api.status)) {
      render();
      return;
    }
    api.command('series-skip-reload');
  });
  $('stop-game').addEventListener('click', openStopConfirmation);
  $('cancel-stop').addEventListener('click', () => stopDialog.close());
  $('confirm-stop').addEventListener('click', () => {
    if (!stopReady(api.status)) {
      stopDialog.close();
      render();
      return;
    }
    stopDialog.close();
    api.command('series-stop');
  });
  $('restart-game').addEventListener('click', openRestartConfirmation);
  $('recover-group').addEventListener('click', () => {
    const status = api.status;
    if (!recoveryReady(status)) return;
    $('recovery-targets').textContent = 'Voyants concernés : ce voyant'
      + status.members.map(member => ', ' + api.name(member.mac)).join('') + '.';
    recoveryDialog.showModal();
  });
  $('cancel-recovery').addEventListener('click', () => recoveryDialog.close());
  $('confirm-recovery').addEventListener('click', () => {
    recoveryDialog.close();
    if (!recoveryReady(api.status)) {
      render();
      return;
    }
    api.command('series-recover');
  });
  $('game-back-link').addEventListener('click', event => {
    const status = api.status;
    if (backNavigationBlocked(status)) {
      event.preventDefault();
      render();
      return;
    }
    if (!canCancelPreparedSession(status)) return;
    event.preventDefault();
    returningAfterPreparationCancel = true;
    render();
  });
  $('cancel-restart').addEventListener('click', () => restartDialog.close());
  $('confirm-restart').addEventListener('click', () => {
    const status = api.status;
    if (!restartReady(status)) {
      restartDialog.close();
      render();
      return;
    }
    restartDialog.close();
    api.command('series-prepare', null, {
      reloadMs: status.series.reloadMs,
      redMs: status.series.redMs,
      greenMs: status.series.greenMs,
      repetitions: status.series.repetitions
    });
  });
  document.addEventListener('prestatir-update', render);
  setInterval(updateTimer, 100);
  render();
})();
