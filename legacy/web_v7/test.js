(() => {
  'use strict';
  const api = window.prestatir;
  document.addEventListener('prestatir-update', () => {
    const status = api.status;
    const leader = status && status.discoveryReady && status.role === 'leader';
    document.getElementById('group-state').textContent = !status ? 'Groupe inconnu.'
      : !leader ? 'Commander depuis le ma\u00eetre du groupe. Cr\u00e9er un groupe si n\u00e9cessaire.'
      : 'Cibles : ce voyant et ' + status.members.length + ' autre(s) voyant(s).';
    document.getElementById('local-output').textContent = status
      ? 'Consigne verte locale : ' + (status.green ? 'allum\u00e9e' : 'non allum\u00e9e') + ' (hors identification).'
      : 'Sortie locale inconnue.';
    document.getElementById('green-on').disabled = !leader || !api.canCommand()
      || status.members.some(member => !member.paired || !member.reachable);
    document.getElementById('green-off').disabled = !leader || !api.canCommand();
  });
})();
