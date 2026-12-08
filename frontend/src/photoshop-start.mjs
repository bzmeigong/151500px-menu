export function photoshopAction(photoshop={}, startup={}) {
  const starting=startup.active && ['starting','waiting-uxp'].includes(startup.phase);
  return {
    label:photoshop.connected?'打开 Photoshop':starting?'正在启动…':'启动 Photoshop',
    disabled:Boolean(photoshop.busy || startup.active && !(photoshop.connected && startup.phase==='unknown')),
    starting:Boolean(starting),
  };
}

export function photoshopStartupMessage(startup={}, photoshop={}) {
  const {phase}=startup;
  if(!phase || phase==='idle' || phase==='ready' || phase==='already-running')return '';
  if(phase==='started' && (!photoshop.connected || photoshop.uxp_ready))return '';
  return startup.message || '';
}
