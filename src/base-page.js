export class BasePage extends $falcon.Page {
  onUnload(...args) {
    try { super.onUnload(...args) } finally { cancelCheck() }
  }
}
let timer = null
export function cancelCheck() {
  if (timer !== null) clearTimeout(timer)
  timer = null
}
export function later(check) {
  cancelCheck()
  timer = setTimeout(() => { timer = null; check() }, 450)
}
