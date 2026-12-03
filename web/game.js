(() => {
  'use strict';
  const api = window.prestatir;
  const $ = id => document.getElementById(id);
  const dialog = $('start-confirmation');
  const skipDialog = $('skip-confirmation');
  const stopDialog = $('stop-confirmation');
  const restartDialog = $('restart-confirmation');
  let timerBaseMs = 0;
  let timerReceivedAt = 0;

  function startReady(status) {
    return Boolean(status && status.discoveryReady && status.role === 'leader' && !status.busy
      && status.series && !status.series.uncertain && status.series.state === 'prepared'
      && status.series.preparedConfirmed
      && status.members.every(member => member.paired && member.reachable && member.clockReady));
  }
  function membersReachable(status) {
    return status.members.every(member => member.paired && member.reachable);
  }
  function skipReady(status) {
    return Boolean(status && status.discoveryReady && status.role === 'leader' && !status.busy
      && status.series && !status.series.uncertain && status.series.state === 'running'
      && status.series.phase === 'reloading' && membersReachable(status)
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
    if (status.series.uncertain) return 'État incertain : Stop reste disponible pour tenter l’arrêt ; départ et préparation sont bloqués. Vérifiez physiquement les voyants.';
    if (status.busy) return 'Une commande est en cours. Attendez sa confirmation.';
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
      + (status.discoveryReady ? ' · joignable' : ' · radio indisponible');
    list.append(master);
    for (const member of status.members) {
      const item = document.createElement('li');
      item.className = 'card';
      item.textContent = targetLabel(status, member);
      list.append(item);
    }
  }
  function operationMessage(status) {
    const operation = status.operation;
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
  function render() {
    const status = api.status;
    if (!status) {
      $('group-readiness').textContent = readinessText(null);
      $('start-game').disabled = true;
      $('skip-reload').disabled = true;
      $('stop-game').disabled = true;
      $('restart-game').disabled = true;
      return;
    }

    timerBaseMs = status.series.remainingMs;
    timerReceivedAt = performance.now();
    $('group-readiness').textContent = readinessText(status);
    $('game-phase').textContent = phaseLabel(status.series.phase);
    $('game-timer').textContent = timerText(status);
    $('game-detail').textContent = phaseDescription(status.series);
    $('game-progress').textContent = status.series.state === 'running'
      && status.series.phase !== 'reloading'
      ? 'Répétition ' + status.series.repetition + ' / ' + status.series.repetitions : '';
    $('game-warning').hidden = !status.series.uncertain;
    $('game-warning').textContent = !status.series.uncertain ? ''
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
    $('start-game').hidden = !showStart;
    $('skip-reload').hidden = !showSkip;
    $('skip-reload').disabled = !skipReady(status);
    $('stop-game').hidden = !showStop;
    $('stop-game').disabled = !stopReady(status);
    $('restart-game').hidden = !showRestart;
    $('restart-game').disabled = !restartReady(status);
    $('select-discipline').hidden = status.series.state !== 'idle' || status.series.uncertain;
    $('game-actions').hidden = !(showStart || showSkip || showStop || showRestart);
    if (status.series.state === 'running' && status.series.phase === 'reloading'
        && !membersReachable(status)) {
      $('game-status').textContent = 'Passer le rechargement est bloqué tant qu’un voyant est injoignable.';
    }
    renderTargets(status);
  }
  function updateTimer() {
    const status = api.status;
    if (status) $('game-timer').textContent = timerText(status);
  }
  function openConfirmation() {
    const status = api.status;
    if (!startReady(status) || !api.canCommand()) return;
    $('start-explanation').textContent = 'Le départ sera synchronisé dans environ 3 secondes. '
      + 'Le rechargement de ' + formatTime(status.series.reloadMs)
      + ' commencera seulement à cette échéance.';
    $('start-targets').textContent = 'Voyants concernés : ce voyant'
      + status.members.map(member => ', ' + api.name(member.mac)).join('') + '.';
    dialog.showModal();
  }
  function openSkipConfirmation() {
    const status = api.status;
    if (!skipReady(status)) return;
    $('skip-explanation').textContent = 'Le rechargement sera passé et la phase rouge commencera. '
      + 'Si un voyant se déconnecte pendant l’envoi, son calendrier peut diverger.';
    $('skip-targets').textContent = 'Voyants concernés : ce voyant'
      + status.members.map(member => ', ' + api.name(member.mac)).join('') + '.';
    skipDialog.showModal();
  }
  function openStopConfirmation() {
    const status = api.status;
    if (!stopReady(status)) return;
    $('stop-explanation').textContent = 'Les voyants joignables seront arrêtés et passeront au rouge. '
      + 'Les confirmations manquantes bloqueront le redémarrage jusqu’à résolution.';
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

  $('start-game').addEventListener('click', openConfirmation);
  $('cancel-start').addEventListener('click', () => dialog.close());
  $('confirm-start').addEventListener('click', () => {
    const status = api.status;
    if (!startReady(status) || !api.canCommand()) {
      dialog.close();
      render();
      return;
    }
    dialog.close();
    api.command('series-start');
  });
  $('skip-reload').addEventListener('click', openSkipConfirmation);
  $('cancel-skip').addEventListener('click', () => skipDialog.close());
  $('confirm-skip').addEventListener('click', () => {
    if (!skipReady(api.status)) {
      skipDialog.close();
      render();
      return;
    }
    skipDialog.close();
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
