import { options } from './profile.js'

// Global.execShell returns only a boolean. Keep the shell vocabulary closed.
export function device(exec, sha, chunks) {
  const root = '/tmp/pendial-run'
  const bin = './pen-' + sha.slice(0, 16)
  const guard = 'test ! -L ' + root + ' && test "$(stat -c %u:%a ' + root + ')" = 0:700 && cd ' + root + ' || exit 1; '
  function run(command) {
    try { return !!exec('(umask 077; ' + command + ') >/dev/null 2>&1') } catch (_) { return false }
  }
  const call = cmd => run(guard + cmd)
  const verify = file => `echo '${sha}  ${file}' | sha256sum -c -`
  function prepare() {
    if (!run('grep -q rk3562-y02-v10 /proc/device-tree/compatible && (mkdir ' + root + ' || test -d ' + root + ')')) return false
    if (call(verify(bin))) return true
    const tmp = 'upload-' + Math.random().toString(36).slice(2)
    try {
      if (!call('set -C; : > ' + tmp)) return false
      for (const part of chunks) {
        if (!/^[a-zA-Z0-9+/=]+$/.test(part) || !call(`printf %s '${part}' >> ${tmp}`)) return false
      }
      return call(`base64 -d ${tmp} | gzip -d > ${tmp}.out && ${verify(tmp + '.out')} && chmod 700 ${tmp}.out && mv ${tmp}.out ${bin}`)
    } finally { call(`rm -f ${tmp} ${tmp}.out`) }
  }
  function read(key) {
    if (key === 'tip' || key === 'shot') {
      if (call(`test ! -e ${key} && (flock -n input.lock true || grep -qx 0 ${key}-state)`)) return 0
      return call(`test -f input.lock && ! flock -n input.lock true && grep -qx 1 ${key}-state`) ? 1 : -1
    }
    if (key !== 'cpu' && key !== 'radio' && key !== 'fps') return -1
    const query = key === 'fps' ? 'cat fps' : `${bin} ${key} -1`
    if (!call(`${query} > ${key}.read`)) return -1
    for (const value of options[key]) if (call(`grep -qx ${value} ${key}.read`)) return value
    return -1
  }
  function write(key, value) {
    if (!Object.prototype.hasOwnProperty.call(options, key) || options[key].indexOf(value) < 0) return false
    if (key === 'cpu') return call(`${bin} cpu ${value} | grep -qx ${value}`)
    if (key === 'radio') return call(`(nohup ${bin} radio ${value}) </dev/null >/dev/null 2>&1 & `)
    if (key === 'tip' || key === 'shot') {
      if (!value) return call('rm -f ' + key)
      return call(`: > ${key} || exit 1; nohup setsid ${bin} watch </dev/null >/dev/null 2>&1 & `)
    }
    if (key === 'fps') {
      // The CLI calls back into Falcon; never wait for it on the UI thread.
      return call(`rm -f fps; (timeout 3 miniapp_cli setRenderConfig max_fps ${value} | grep -Eq '"ret"[ ]*:[ ]*0' && echo ${value} > fps) </dev/null >/dev/null 2>&1 & `)
    }
    return false
  }
  return { prepare, read, write }
}
