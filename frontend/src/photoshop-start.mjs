export function photoshopAction(photoshop={}, startup={}) {
  const starting=startup.active && ['starting','waiting-uxp'].includes(startup.phase);
  return {
    label:photoshop.connected?'打开 Photoshop':starting?'正在启动…':'启动 Photoshop',
    disabled:Boolean(photoshop.busy || startup.active && !(photoshop.connected && startup.phase==='unknown')),
    starting:Boolean(starting),
  };
}

export function photoshopStartupMessage(startup={}) {
  return startup.phase && startup.phase!=='idle' ? startup.message || '' : '';
}
