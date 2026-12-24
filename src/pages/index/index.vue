<template>
  <div class="desk">
    <scroller class="rail" scrollDirection="vertical" :showScrollbar="true">
      <div class="menu">
        <div v-for="(item,i) in tabs" :key="item.key" :class="i===tab?'chosen':'entry'" @click="select(i)">
          <div :class="i===tab?'tick':'spacer'"></div>
          <text :class="i===tab?'selectedName':'name'">{{ item.name }}</text>
        </div>
      </div>
    </scroller>
    <div v-if="active.key==='about'" class="about">
      <div class="identity">
        <image class="logo" :src="logo" width="112" height="112"></image>
        <div class="brand">
          <text class="wordmark">Scene</text>
          <text class="version">Y02   /   v{{ version }}</text>
        </div>
      </div>
      <text class="intro">为有道 Y02 词典笔设计的硬件调节工具。</text>
      <text class="intro">调节帧率和 CPU 频率，管理笔头防误触、截屏与休眠。</text>
      <text class="author">作者   Guzhuooo</text>
    </div>
    <div v-else class="main">
      <div class="head">
        <text class="title">{{ active.title }}</text>
        <text class="tag" @click="refresh">{{ ready ? '刷新' : '重试连接' }}</text>
      </div>
      <text class="hint">{{ active.note }}</text>
      <div class="choices">
        <div v-for="(v,i) in values" :key="v" :class="current===v?'picked':'keycap'" @click="apply(v)">
          <text :class="current===v?'dark':'light'">{{ active.labels[i] }}</text>
        </div>
      </div>
      <text class="message">{{ message }}</text>
    </div>
  </div>
</template>
<script>
import G from 'global'
import logo from '../../../icon.png?base64'
import info from '../../../package.json'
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
  { key: 'radio', name: '休眠断网', title: '自动熄屏后深睡', note: '深睡会关闭蓝牙和 Wi-Fi。停用整机自动深睡会增加耗电。', labels: ['原厂 10 分钟', '30 分钟', '停用深睡'] },
  { key: 'about', name: '关于' }
]
export default {
  data() { return { tabs, logo, version: info.version, tab: 0, current: -1, ready: false, busy: false, pending: -1, message: '正在读取设备…' } },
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
      if (this.busy || this.active.key === 'about') return
      this.pending = -1
      if (!this.ready) this.ready = api.prepare()
      if (!this.ready) { this.message = '无法连接 Y02，请检查设备权限并重试'; return }
      const key = this.active.key
      this.current = api.read(key)
      if (this.current < 0) this.message = key === 'fps' ? '尚未设置，请选择帧率上限' : '状态未知，请刷新或恢复系统设置'
      else this.message = { fps:'显示上次提交的上限，不是实时帧率', shot:'截图目录：/userdisk/Pictures/', cpu:'当前读取 CPU 策略范围', tip:'设置在本次开机内有效', radio:'仅显示上次请求或原厂值，重启后复原' }[key]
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
        this.message = result !== value ? '未确认生效，请刷新检查' : key === 'fps' ? '已提交帧率上限，不是实时帧率' : key === 'radio' ? '已请求重载，实际深睡受 USB 和播放状态影响' : key === 'shot' && value ? '保存到 /userdisk/Pictures/' : '已更新，本次开机内有效'
      }
      later(() => verify(3))
    }
  }
}
</script>
<style>
.desk { width:936px; height:280px; flex-direction:row; background-color:#101113; }
.rail { width:210px; height:280px; background-color:#191a1d; }
.menu { width:210px; height:376px; flex-direction:column; align-items:center; padding-top:8px; }
.chosen,.entry { width:190px; height:56px; margin-bottom:4px; flex-direction:row; align-items:center; border-radius:14px; }
.chosen { background-color:#35363a; }
.tick,.spacer { width:4px; height:22px; margin-left:12px; margin-right:14px; border-radius:2px; }
.tick { background-color:#f5f5f6; }
.name,.selectedName { font-size:24px; color:#b9bbc0; }
.selectedName { font-weight:bold; color:#f5f5f6; }
.main,.about { width:726px; height:280px; flex-direction:column; padding-left:30px; }
.head { width:666px; height:78px; flex-direction:row; align-items:center; justify-content:space-between; }
.title { font-size:34px; color:#f5f5f6; font-weight:bold; }
.tag { width:114px; height:46px; line-height:46px; text-align:center; border-radius:23px; background-color:#26272b; font-size:20px; color:#f5f5f6; }
.hint { font-size:21px; height:44px; color:#b9bbc0; }
.choices { width:674px; height:92px; flex-direction:row; }
.picked,.keycap { flex:1; height:88px; margin-right:8px; border-radius:16px; align-items:center; justify-content:center; background-color:#26272b; }
.picked { background-color:#f5f5f6; }
.dark,.light { height:50px; line-height:50px; font-size:27px; font-weight:bold; color:#f5f5f6; }
.dark { color:#101113; }
.message { height:62px; line-height:62px; font-size:20px; color:#b9bbc0; }
.identity { width:666px; height:134px; flex-direction:row; align-items:center; }
.logo { width:112px; height:112px; }
.brand { margin-left:16px; flex-direction:column; }
.wordmark { font-size:42px; font-weight:bold; color:#f5f5f6; }
.version { font-size:20px; color:#b9bbc0; margin-top:4px; }
.intro { height:36px; font-size:22px; color:#b9bbc0; }
.author { height:62px; line-height:62px; font-size:23px; font-weight:bold; color:#f5f5f6; }
</style>
