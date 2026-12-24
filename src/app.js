import { width } from './profile.js'
import { BasePage } from './base-page.js'
export default class App extends $falcon.App {
  onLaunch(options) {
    super.onLaunch(options)
    this.setViewPort(width)
    $falcon.useDefaultBasePageClass(BasePage)
  }
}
