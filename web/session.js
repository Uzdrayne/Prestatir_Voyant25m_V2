(() => {
  'use strict';
  const api = window.prestatir;
  const $ = id => document.getElementById(id);
  const customDefaults = { redMs: 7000, greenMs: 3000, repetitions: 3 };
  let catalog = null, selectedConfig = null;
  const dialog = $('prepare-confirmation');
  const startDialog = $('start-confirmation');

  function seconds(ms) {
    const value = ms / 1000;
    return Number.isInteger(value) ? String(value) : value.toFixed(1);
  }
  function configSummary(config) {
    return config.name + ' · rouge ' + seconds(config.redMs) + ' s · vert ' + seconds(config.greenMs)
      + ' s · ' + config.repetitions + ' répétition(s) · rechargement ' + seconds(config.reloadMs) + ' s';
  }
  function presetConfig(preset, reloadMs) {
    return {
      id: preset.id,
      name: preset.name,
      redMs: preset.redMs,
      greenMs: preset.greenMs,
      repetitions: preset.repetitions,
      reloadMs,
      custom: false
    };
  }
  function rollbackUncertain(operation) {
    return Boolean(operation && operation.action === 'series-prepare'
      && operation.rollbackAttempted && !operation.rollbackComplete);
  }
  function groupReady(status) {
    return Boolean(status && status.discoveryReady && status.role === 'leader' && !status.busy
      && status.series && !status.series.uncertain
      && (status.series.state === 'idle' || status.series.state === 'finished')
      && status.members.every(member => member.paired && member.reachable && member.clockReady));
  }
  function startReady(status) {
    return Boolean(status && status.discoveryReady && status.role === 'leader' && !status.busy
      && status.series && !status.series.uncertain && status.series.state === 'prepared'
      && status.series.preparedConfirmed
      && status.members.every(member => member.paired && member.reachable && member.clockReady));
  }
  function readinessText(status) {
    if (!status) return 'Connexion au voyant en cours…';
    if (!status.discoveryReady) return 'Radio indisponible : la disponibilité du groupe est inconnue.';
    if (status.role === 'follower') return 'Ce voyant est piloté par le maître. Ouvrez cette page depuis le voyant maître.';
    if (status.role !== 'leader') return 'Commencez par créer votre groupe et ajouter les voyants souhaités.';
    if (status.series.uncertain) return 'Annulation non confirmée. Arrêtez les essais et vérifiez tous les voyants avant de redémarrer le maître.';
    if (status.busy) return 'Une commande est en cours. Attendez sa confirmation avant de continuer.';
    if (status.series.state === 'prepared') return 'Séance préparée. Vérifiez la liaison et les horloges avant le départ.';
    if (status.series.state === 'scheduled') return 'Un départ synchronisé est programmé ; attendez son résultat.';
    if (status.series.state === 'running') return 'Une séance est en cours sur les voyants.';
    if (status.series.state === 'finished') return 'Séance terminée. Une nouvelle préparation est possible.';
    const unpaired = status.members.find(member => !member.paired);
    if (unpaired) return 'Appairage non confirmé pour ' + api.name(unpaired.mac) + '.';
    const unreachable = status.members.find(member => !member.reachable);
    if (unreachable) return 'Liaison non confirmée pour ' + api.name(unreachable.mac) + '.';
    const unsynchronized = status.members.find(member => !member.clockReady);
    if (unsynchronized) return 'Synchronisation de ' + api.name(unsynchronized.mac) + ' en cours ou insuffisante.';
    return status.members.length
      ? 'Groupe prêt : tous les voyants sont appairés, joignables et synchronisés.'
      : 'Groupe prêt : le maître peut fonctionner seul.';
  }
  function range(parent, label, min, max, step, value, format, onInput) {
    const row = document.createElement('label');
    row.className = 'session-slider';
    const title = document.createElement('span');
    title.className = 'session-slider-title';
    title.textContent = label + ' : ' + format(value);
    const input = document.createElement('input');
    input.type = 'range';
    input.min = String(min);
    input.max = String(max);
    input.step = String(step);
    input.value = String(value);
    input.addEventListener('input', () => {
      const next = Number(input.value);
      title.textContent = label + ' : ' + format(next);
      onInput(next);
      update();
    });
    row.append(title, input);
    parent.append(row);
  }
  function choose(config) {
    selectedConfig = config;
    renderOptions();
    update();
  }
  function renderOptions() {
    const options = $('discipline-options');
    const controls = $('custom-controls');
    options.replaceChildren();
    controls.replaceChildren();
    if (!catalog || !selectedConfig) return;

    for (const preset of catalog.presets) {
      const choice = document.createElement('button');
      choice.type = 'button';
      choice.className = 'discipline-choice' + (!selectedConfig.custom && selectedConfig.id === preset.id ? ' selected' : '');
      choice.setAttribute('aria-pressed', String(!selectedConfig.custom && selectedConfig.id === preset.id));
      const name = document.createElement('b');
      name.textContent = preset.name;
      const summary = document.createElement('small');
      summary.textContent = 'Rouge ' + seconds(preset.redMs) + ' s · vert ' + seconds(preset.greenMs)
        + ' s · ' + preset.repetitions + ' répétition(s)';
      choice.append(name, summary);
      choice.addEventListener('click', () => choose(presetConfig(preset, selectedConfig.reloadMs)));
      options.append(choice);
    }

    const custom = document.createElement('button');
    custom.type = 'button';
    custom.className = 'discipline-choice' + (selectedConfig.custom ? ' selected' : '');
    custom.setAttribute('aria-pressed', String(selectedConfig.custom));
    const customName = document.createElement('b');
    customName.textContent = 'Personnalisée';
    const customSummary = document.createElement('small');
    customSummary.textContent = 'Définir les durées et répétitions';
    custom.append(customName, customSummary);
    custom.addEventListener('click', () => choose({
      id: 'custom',
      name: 'Personnalisée',
      ...customDefaults,
      reloadMs: selectedConfig.reloadMs,
      custom: true
    }));
    options.append(custom);

    if (selectedConfig.custom) {
      const customControls = document.createElement('div');
      customControls.className = 'session-controls';
      range(customControls, 'Durée rouge', 0, 30, 1, seconds(selectedConfig.redMs), value => value + ' s', value => {
        selectedConfig.redMs = value * 1000;
        customDefaults.redMs = selectedConfig.redMs;
      });
      range(customControls, 'Durée verte', 1, 90, 1, seconds(selectedConfig.greenMs), value => value + ' s', value => {
        selectedConfig.greenMs = value * 1000;
        customDefaults.greenMs = selectedConfig.greenMs;
      });
      range(customControls, 'Répétitions', 1, 20, 1, selectedConfig.repetitions,
        value => String(value), value => {
          selectedConfig.repetitions = value;
          customDefaults.repetitions = value;
        });
      controls.append(customControls);
    }

    const reload = document.createElement('div');
    reload.className = 'session-controls';
    range(reload, 'Temps de rechargement', 5, 180, 5, selectedConfig.reloadMs / 1000,
      value => value + ' s', value => { selectedConfig.reloadMs = value * 1000; });
    controls.append(reload);
    $('selection-summary').textContent = configSummary(selectedConfig);
  }
  function update() {
    const status = api.status;
    const ready = groupReady(status);
    $('group-readiness').textContent = readinessText(status);
    $('selection-summary').textContent = selectedConfig ? configSummary(selectedConfig) : '';
    $('discipline-fields').disabled = !catalog || !ready;
    $('prepare-session').disabled = !selectedConfig || !ready || !api.canCommand();
    $('start-session').disabled = !startReady(status) || !api.canCommand();
    $('start-status').textContent = !status ? 'État du départ inconnu.'
      : status.series.uncertain ? 'Annulation non confirmée : un voyant peut démarrer seul.'
      : status.operation.action === 'series-start' && status.operation.rollingBack ? 'Annulation des départs en cours…'
      : status.operation.action === 'series-start' && status.operation.rollbackAttempted
        ? 'Départ échoué ; annulation confirmée. Préparez à nouveau la séance.'
      : status.operation.action === 'series-start' && status.operation.running ? 'Confirmations de départ en cours…'
      : status.series.state === 'scheduled' ? 'Départ programmé ; les voyants attendent leur échéance.'
      : status.series.state === 'running' ? 'Séance en cours.'
      : status.series.state === 'finished' ? 'Séance terminée.'
      : startReady(status) ? 'Prêt à programmer le départ.'
      : 'Le départ nécessite une préparation confirmée et des horloges qualifiées.';

    const operation = status && status.operation;
    const operationStatus = $('operation-status');
    if (operation && operation.action === 'series-prepare') {
      operationStatus.textContent = operation.rollingBack
        ? 'Préparation partielle : annulation en cours…'
        : rollbackUncertain(operation) ? 'Échec : annulation non confirmée.'
        : operation.rollbackAttempted ? 'Préparation échouée ; annulation confirmée.'
        : operation.running ? 'En attente des confirmations des voyants…'
        : operation.result === 'ok' ? 'Préparation confirmée. La séance n’a pas démarré.'
        : '';
    } else {
      operationStatus.textContent = '';
    }
  }
  function loadCatalog() {
    fetch('/api/disciplines', { cache: 'no-store' }).then(response => {
      if (!response.ok) throw new Error('HTTP ' + response.status);
      return response.json();
    }).then(value => {
      const valid = value && Number.isSafeInteger(value.defaultReloadMs) && value.defaultReloadMs > 0
        && Array.isArray(value.presets) && value.presets.length > 0
        && value.presets.every(preset => Number.isInteger(preset.id) && typeof preset.name === 'string'
          && Number.isSafeInteger(preset.redMs) && Number.isSafeInteger(preset.greenMs)
          && Number.isInteger(preset.repetitions));
      if (!valid) throw new Error('invalid discipline catalog');
      catalog = value;
      selectedConfig = presetConfig(value.presets[0], value.defaultReloadMs);
      renderOptions();
      $('session-error').hidden = true;
      update();
    }).catch(error => {
      console.error('Discipline catalog unavailable:', error);
      $('session-error').textContent = 'Impossible de charger les disciplines. Vérifiez la connexion puis actualisez la page.';
      $('session-error').hidden = false;
    });
  }
  function openConfirmation() {
    if (!groupReady(api.status) || !api.canCommand() || !selectedConfig) return;
    $('confirmation-config').textContent = configSummary(selectedConfig);
    $('confirmation-targets').textContent = 'Voyants concernés : ce voyant'
      + api.status.members.map(member => ', ' + api.name(member.mac)).join('') + '.';
    dialog.showModal();
  }
  $('prepare-session').addEventListener('click', openConfirmation);
  $('cancel-prepare').addEventListener('click', () => dialog.close());
  $('confirm-prepare').addEventListener('click', () => {
    if (!groupReady(api.status) || !api.canCommand() || !selectedConfig) {
      dialog.close();
      update();
      return;
    }
    const { reloadMs, redMs, greenMs, repetitions } = selectedConfig;
    dialog.close();
    api.command('series-prepare', null, { reloadMs, redMs, greenMs, repetitions });
  });
  $('start-session').addEventListener('click', () => {
    if (!startReady(api.status) || !api.canCommand()) return;
    $('start-targets').textContent = 'Voyants concernés : ce voyant'
      + api.status.members.map(member => ', ' + api.name(member.mac)).join('') + '.';
    startDialog.showModal();
  });
  $('cancel-start').addEventListener('click', () => startDialog.close());
  $('confirm-start').addEventListener('click', () => {
    if (!startReady(api.status) || !api.canCommand()) {
      startDialog.close();
      update();
      return;
    }
    startDialog.close();
    api.command('series-start');
  });
  document.addEventListener('prestatir-update', update);
  loadCatalog();
  update();
})();
