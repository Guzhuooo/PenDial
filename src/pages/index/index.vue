<template>
  <div class="desk">
    <div class="rail">
      <text v-for="(item,i) in tabs" :key="item.key" :class="i===tab?'chosen':'entry'" @click="select(i)">{{ item.name }}</text>
    </div>
    <div class="main">
      <div class="head">
        <text class="title">{{ active.title }}</text>
        <text class="tag" @click="refresh">{{ ready ? 'Y02   /   刷新' : '重试连接' }}</text>
      </div>
      <text class="hint">{{ active.note }}</text>
      <div class="choices">
        <div v-for="(v,i) in values" :key="v" :class="current===v?'picked':'keycap'" @click="apply(v)">
          <text :class="current===v?'dark':'light'">{{ active.labels[i] }}</text>
          <div :class="current===v?'mark':'blank'"></div>
        </div>
      </div>
      <text class="message">{{ message }}</text>
    </div>
  </div>
</template>
<script>
import G from 'global'
import { options } from '../../profile.js'
import { sha, chunks } from '../../binary.js'
import { device } from '../../device.js'
import { later, cancelCheck } from '../../base-page.js'
let manager
const api = device(cmd => {
  if (!manager) manager = new G.Global()
  return manager.execShell(cmd)
}, sha, chunks)
const tabs = [
  { key: 'fps', name: '屏幕帧率', title: '渲染上限', note: '仅调节 Falcon 界面，实际帧率取决于负载。', labels: ['30 帧', '45 帧', '60 帧'] },
  { key: 'tip', name: '笔头防误触', title: '熄屏时屏蔽笔头', note: '仅拦截按压事件，亮屏后恢复。硬件仍可能唤醒。', labels: ['正常响应', '熄屏屏蔽'] },
  { key: 'shot', name: '组合截屏', title: 'Home + 电源键', note: '同时按下截屏，松开两键后可再次截屏。保留原按键动作。', labels: ['关闭', '开启'] },
  { key: 'cpu', name: 'CPU 锁频', title: '处理器频率  /  MHz', note: '锁频可能增加发热和耗电。选「系统」恢复原频率范围。', labels: ['系统','408','600','816','1008','1200','1416'] },
  { key: 'radio', name: '休眠断网', title: '自动熄屏后深睡', note: '深睡会关闭蓝牙和 Wi-Fi。停用整机自动深睡会增加耗电。', labels: ['原厂 10 分钟', '30 分钟', '停用深睡'] }
]
export default {
  data() { return { tabs, tab: 0, current: -1, ready: false, busy: false, pending: -1, message: '正在读取设备…' } },
  computed: {
    active() { return tabs[this.tab] },
    values() { return options[this.active.key] }
  },
  mounted() { this.refresh() },
  methods: {
    onShow() { this.refresh() },
    onHide() { this.stop() },
    onUnload() { this.stop() },
    stop() { cancelCheck(); this.busy = false; this.pending = -1 },
    select(i) { if (!this.busy) { this.tab = i; this.refresh() } },
    refresh() {
      if (this.busy) return
      this.pending = -1
      if (!this.ready) this.ready = api.prepare()
      if (!this.ready) { this.message = '无法连接 Y02，请检查设备权限并重试'; return }
      const key = this.active.key
      this.current = api.read(key)
      if (this.current < 0) this.message = key === 'fps' ? '尚未设置，请选择帧率上限' : '状态未知，请刷新或恢复系统设置'
      else this.message = { fps:'显示上次提交的上限，不是实时帧率', shot:'截图目录：/userdata/PenDial/', cpu:'当前读取 CPU 策略范围', tip:'设置在本次开机内有效', radio:'仅显示上次请求或原厂值，重启后复原' }[key]
    },
    apply(value) {
      if (!this.ready || this.busy) return
      const key = this.active.key
      if (key === 'radio' && this.pending !== value) {
        this.pending = value
        this.message = '将重新加载整机休眠规则，再点同一选项确认'
        return
      }
      this.pending = -1
      if (!api.write(key, value)) { this.message = '未能应用，请检查权限后重试'; return }
      this.busy = true
      this.message = '正在核对…'
      const verify = retries => {
        const result = api.read(key)
        if (result !== value && retries > 0) { later(() => verify(retries - 1)); return }
        this.current = result
        this.busy = false
        this.message = result !== value ? '未确认生效，请刷新检查' : key === 'fps' ? '已提交帧率上限，不是实时帧率' : key === 'radio' ? '已请求重载，实际深睡受 USB 和播放状态影响' : key === 'shot' && value ? '保存到 /userdata/PenDial/' : '已更新，本次开机内有效'
      }
      later(() => verify(3))
    }
  }
}
</script>
<style>
.desk { width:936px; height:280px; flex-direction:row; background-color:#153453; }
.rail { width:212px; height:280px; flex-direction:column; background-color:#102842; align-items:center; justify-content:center; }
.chosen,.entry { width:188px; height:52px; line-height:52px; font-size:24px; text-align:center; border-radius:13px; color:#a6c9dd; }
.chosen { background-color:#69e1c5; color:#102842; font-weight:bold; }
.main { width:724px; height:280px; flex-direction:column; padding-left:26px; }
.head { width:672px; height:74px; flex-direction:row; align-items:center; justify-content:space-between; }
.title { font-size:32px; color:#ffffff; font-weight:bold; }
.tag { width:152px; height:56px; line-height:56px; text-align:right; font-size:20px; color:#69e1c5; }
.hint { font-size:21px; height:42px; color:#a6c9dd; }
.choices { width:680px; height:92px; flex-direction:row; }
.picked,.keycap { flex:1; height:88px; margin-right:8px; border-radius:14px; align-items:center; justify-content:center; flex-direction:column; background-color:#254c70; }
.picked { background-color:#69e1c5; }
.dark,.light { height:48px; line-height:48px; font-size:26px; font-weight:bold; color:#ffffff; }
.dark { color:#102842; }
.mark,.blank { width:24px; height:5px; border-radius:3px; }
.mark { background-color:#153453; }
.message { height:64px; line-height:64px; font-size:20px; color:#ffcb70; }
</style>
