# !/usr/bin/env python
# -*- coding: utf-8 -*-
 
#
# Copyright (c) 2026 Huawei Device Co., Ltd.
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#

"""
#
#  文 件 名: audio_online_music_playback_0002.py
#  文件说明: audio_test_0002 在线音乐播放功能验证
#
#
#    用例要求:
#        1.打开华为音乐
#        2.点击一首音乐播放
#        3.暂停、恢复播放
#        4.拖动进度条
#        5.调整音量
#        6.上下一首切换
#    限制条件:远程真机听不到声音
#    验证策略:hidumper -s 3009解析StreamStatus替代听觉判断
#    验证点:
#        VP1: 华为音乐启动成功(首页可见)
#        VP2: 播放时RENDER流STARTED
#        VP3: 暂停=PAUSED,恢复=STARTED
#        VP4: 拖动进度条后播放时间变化
#        VP5: 音量键调整后MUSIC音量值变化
#        VP6: 上/下一首切换后歌曲名变化且流保持STARTED
#
"""

import os
import re
import sys
import time

# 添加项目根目录到path,以便导入shared/audio模块
PROJECT_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, PROJECT_ROOT)

from devicetest.core.test_case import TestCase, Step, MESSAGE
from hypium import UiDriver, BY, KeyCode
from shared.device_base import DeviceBase
from audio.common.audio_monitor import AudioMonitor

MUSIC_PACKAGE = "com.huawei.hmsapp.music"
# 该应用Ability名为短名MainAbility（bm dump中name字段），不是全限定名
MUSIC_ABILITY = "MainAbility"

# 首次启动/系统引导可能出现的弹窗按钮（按优先级）
POPUP_BUTTONS = ["同意", "允许", "取消", "跳过", "我知道了", "以后再说"]

# 活动弹窗（如“免费领1个月超钻会员”）会遮挡底部tab和歌曲列表，需先关闭
PROMO_POPUP_TEXTS = [
    "点击领取", "免费领1个月超钻会员", "立即领取",
    "超钻会员低至9.9元/月", "加送周卡享不停", "立即查看",
]
POPUP_CLOSE_TEXTS = ["×", "✕", "关闭", "我知道了", "以后再说", "跳过"]


class AudioOnlineMusicPlayback0002(TestCase):
    def __init__(self, configs):
        self.tag = self.__class__.__name__
        TestCase.__init__(self, self.tag, configs)
        self.driver = UiDriver(self.device1)

        # 公共模块
        self.dev = DeviceBase(self.driver)
        self.audio = AudioMonitor(self.driver, log_func=MESSAGE)

    def setup(self):
        Step("预置工作:初始化设备")
        self.driver.unlock()
        self.dev.set_screen_timeout(86400000)

        Step("预置工作:停止残留播放并清理后台")
        self._force_stop_music()
        self.dev.clear_recent_tasks()

        Step("预置工作:检查网络连通性")
        self.network_ok = self._check_network()
        if self.network_ok:
            MESSAGE("[预置] 网络连通正常")
        else:
            MESSAGE("[预置] 网络不通，在线播放可能失败")
        
        Step("预置工作:采集音频策略服务基线(空闲态)")
        self.audio.capture_baseline()
        baseline_render = self.audio.get_baseline_dump("render")
        if baseline_render:
            MESSAGE(f"[预置] AudioPolicyService(SA3009)可用,基线dump长度={len(baseline_render)}")
        else:
            MESSAGE("[ERROR] AudioPolicyService(SA3009)无输出！基线采集失败")

    def process(self):
        vp1_launch, vp1_login = self._vp1_launch_music()
        vp2_play = self._vp2_play_music()
        vp3_pause_resume = self._vp3_pause_resume()
        vp4_seek = self._vp4_seek()
        vp5_volume = self._vp5_volume()
        vp6_switch = self._vp6_switch_song()

        Step("步骤8: 结果汇总")
        results = {
            "VP1 华为音乐启动成功(首页可见)": vp1_launch,
            "VP1b 华为账号已登录(辅助)": vp1_login,
            "VP2 音乐播放(RENDER流STARTED)": vp2_play,
            "VP3 暂停/恢复播放": vp3_pause_resume,
            "VP4 拖动进度条": vp4_seek,
            "VP5 音量调整": vp5_volume,
            "VP6 上/下一首切换": vp6_switch,
        }

        MESSAGE("=" * 50)
        MESSAGE("audio_test_0002 验证结果汇总:")
        for item, result in results.item():
            status = "PASS" if result else "FAIL"
            MESSAGE(f"  [{status}] {item}")
        MESSAGE("=" * 50)

        core_items = [
            "VP1 华为音乐启动成功(首页可见)",
            "VP2 音乐播放(RENDER流STARTED)",
            "VP3 暂停/恢复播放",
            "VP4 拖动进度条",
            "VP5 音量调整",
            "VP6 上/下一首切换",
        ]
        core_pass = all(results.get(item, False) for item in core_items)
        if core_pass:
            MESSAGE("核心验证通过: 在线音乐播放/暂停/拖动/音量/切歌均正常")
        else:
            fail_items = [item for item in core_items if not results.get(item, False)]
            MESSAGE(f"核心验证失败项: {fail_items}")
            raise ValueError(f"核心验证失败，未通过项： {fail_items}")

    def teardown(self):
        Step("清理工作: 停止播放并清理后台")
        try:
            self._force_stop_music()
            self.dev.clear_recent_tasks()
        except Exception as e:
            MESSAGE(f"清理异常: {e}")

    def _force_stop_music(self):
        """强制停止音乐应用，保证从干净状态开始"""
        self.driver.shell(f"aa force-stop {MUSIC_PACKAGE}")
        self.driver.wait(2)

    def _check_network(self):
        """检查设备网络连通性(ping百度)"""
        out = self.driver.shell("ping -c 1 -W 2 www.baidu.com")
        if not out:
            return False
        return "1 received" in out or "ttl=" in out

    def _dismiss_popups(self):
        """循环关闭首次启动/系统引导弹窗(隐私协议/通知授权/小艺引导等)"""
        for _ in range(6):
            clicked = False
            for btn_text in POPUP_BUTTONS:
                btn = self.driver.find_component(BY.text(btn_text))
                if not btn:
                    continue
                MESSAGE(f"[弹窗] 点击'{btn_text}'")
                try:
                    btn.click()
                except Exception as e:
                    MESSAGE(f"[弹窗] 点击'{btn_text}'异常: {e}")
                self.driver.wait(1)
                clicked = True
                break
            if not clicked:
                break

    def _vp1_launch_music(self):
        """VP1: 启动华为音乐并校验账号登录态"""
        Step("步骤1: 启动华为音乐")
        self.driver.start_app(package_name=MUSIC_PACKAGE,
                              page_name=MUSIC_ABILITY)
        self.driver.wait(5)

        # 首启弹窗(隐私协议/通知授权)是异步出现的,需多伦“关弹窗->查首页”
        launched = False
        for attempt in range(4):
            self._dismiss_popups()
            if self.driver.find_component(BY.text("首页")):
                launched = True
                break
            MESSAGE(f"[VP1] 第{attempt + 1}次未确认首页，等待弹窗后重试")
            self.driver.wait(3)
        if launched:
            MESSAGE("[VP1] 华为音乐启动成功，首页可见")
        else:
            MESSAGE("[VP1] 未找到首页，启动可能失败")
            self.driver.capture_screen("vp1_launch_fail.jpeg")

        Step("步骤2: 校验华为账号登录状态")
        logged_in = self._check_account_login()
        if logged_in:
            MESSAGE("[VP1b] 华为账号已登录")
        else:
            MESSAGE("[VP1b] 未确认账号登录态（不影响播放验证）")

        # 回到首页准备播放（活动弹窗会遮挡底部tab，导致点击无效）
        if self._switch_to_home():
            MESSAGE("[VP1] 已回到首页")
        else:
            MESSAGE("[VP1] 未能确认回到首页")
        return launched, logged_in

    def _check_account_login(self):
        """进入‘我的’页读取用户名，判断是否已登录"""
        mine_tab = self.driver.find_component(BY.text("我的"))
        if not mine_tab:
            return False
        try:
            mine_tab.click()
        except Exception as e:
            MESSAGE(f"[账号] 打开‘我的’异常: {e}")
            return False
        self.driver.wait(2)

        user_name = self.driver.find_component(BY.key("paf_mine_user_name"))
        if not user_name:
            return False
        try:
            text = user_name.getText()
        except Exception as e:
            MESSAGE(f"[账号] 读取用户名异常: {e}")
            return False
        MESSAGE(f"[账号] 当前登录账号: {text}")
        return bool(text and text.strip())

    def _vp2_play_music(self):
        """VP2: 播放音乐,RENDER流应该为STARTED"""
        Step("步骤3: 播放一首音乐")
        self._start_playback()
        # 部分入口(如排行榜)点击后只进入详情页,需再点播放按钮
        if self.audio.get_render_stream_status() != "STARTED":
            MESSAGE("[VP2] 首次点击未开始播放,尝试点击播放按钮")
            self._ensure_playing()

        MESSAGE("监测播放期间的RENDER流(对比空闲态基线)")
        playing = self.audio.monitor_render_stream(duration=8, interval=0.5, break_on_found=True)
        status = self.audio.get_render_stream_status()
        if playing and status == "STARTED":
            MESSAGE("[VP2] 音乐正在播放(RENDER流STARTED)")
            return True
        MESSAGE(f"[VP2] 未检测到播放中(RENDER流={status})")
        self.driver.capture_screen("vp2_no_playback.jpeg")
        return False

    def _start_playback(self):
        """从首页推荐卡片或排行榜启动播放；若已恢复到大播放器则直接点击播放"""
        if self.driver.find_component(BY.key("big_player")):
            MESSAGE("[播放] 已处于播放器页面,直接点击播放")
            play_btn = self.driver.find_component(BY.key("play_button_layout"))
            if play_btn:
                play_btn.click()
                self.driver.wait(3)
            return

        # 首页内容异步加载，需轮询等待推荐卡片出现
        song = self._find_component_retry("SlideImageCard.Text.name", retries=6, interval=2)
        if song:
            try:
                MESSAGE(f"[播放] 点击推荐歌曲: {song.getText()}")
            except Exception:
                MESSAGE("[播放] 点击首页推荐歌曲")
            song.click()
            self.driver.wait(3)
            return

        # 可能被活动弹窗遮挡或仍停留在“我的”页，关闭弹窗并切回首页
        self._dismiss_promo_popup()
        self._switch_to_home()
        song = self._find_component_retry("SlideImageCard.Text.name", retries=3, interval=2)
        if song:
            try:
                MESSAGE(f"[播放] 点击推荐歌曲: {song.getText()}")
            except Exception:
                MESSAGE("[播放] 点击首页推荐歌曲")
            song.click()
            self.driver.wait(3)
            return

        MESSAGE("[播放] 首页无推荐卡片,尝试排行榜")
        rank = self.driver.find_component(BY.text("排行榜"))
        if rank:
            rank.click()
            self.driver.wait(3)
        item = self._find_component_retry("music_compid_memberlistitem_name_text")
        if item:
            item.click()
            self.driver.wait(3)

    def _open_player_page(self):
        """打开大播放器页面(点击迷你播放器封面),带重试"""
        for _ in range(3):
            if self.driver.find_component(BY.key("big_player")):
                return True
            mini = self.driver.find_component(BY.key("progress"))
            if not mini:
                self.driver.wait(1)
                continue
            try:
                mini.click()
            except Exception as e:
                MESSAGE(f"[播放器] 打开大播放器异常: {e}")
                self.driver.wait(1)
                continue
            self.driver.wait(2)
            if self.driver.find_component(BY.key("big_player")):
                return True
        MESSAGE("[播放器] 未找到迷你播放器或大播放器")
        return False

    def _vp3_pause_resume(self):
        """VP3: 暂停=PAUSED, 恢复=STARTED"""
        Step("步骤4: 暂停/恢复播放")
        if not self._open_player_page():
            MESSAGE("[VP3] 无法打开播放器页面")
            return False

        play_btn = self._find_component_retry("play_button_layout")
        if not play_btn:
            MESSAGE("[VP3] 未找到播放/暂停按钮")
            return False
        play_btn.click()
        paused = self._wait_stream_status("PAUSED")
        MESSAGE(f"[VP3] 暂停后RENDER流状态: {'PAUSED' if paused else '非PAUSED'}")

        play_btn = self._find_component_retry("play_button_layout")
        if not play_btn:
            MESSAGE("[VP3] 恢复时未找到播放按钮")
            return False
        play_btn.click()
        resumed = self._wait_stream_status("STARTED")
        MESSAGE(f"[VP3] 恢复后RENDER流状态: {'STARTED' if resumed else '非STARTED'}")
        return paused and resumed

    def _vp4_seek(self):
        """VP4: 暂停态下拖动进度条,校验播放时间变化"""
        Step("步骤5: 拖动进度条")
        if not self._ensure_paused():
            MESSAGE("[VP4] 无法进入暂停态,跳过拖动校验")
            return False

        before = self._get_playtime()
        seekbar = self._find_component_retry("play_sample_seekbar")
        if not seekbar:
            MESSAGE("[VP4] 未找到进度条")
            self._ensure_playing()
            return False

        bounds = seekbar.getBounds()
        y = (bounds.top + bounds.bottom) // 2
        width = bounds.right - bounds.left
        start_x = int(bounds.left + width * 0.2)
        end_x = int(bounds.left + width * 0.8)
        MESSAGE(f"[Vp4] 拖动进度条 ({start_x},{y}) -> ({end_x},{y})")
        self.driver.drag((start_x, y), (end_x, y), drag_time=1)
        self.driver.wait(2)

        after = self._get_playtime()
        MESSAGE(f"[VP4] 拖动前={before}, 拖动后={after}")
        seek_ok = bool(before and after and before != after)
        self._ensure_playing()
        return seek_ok

    def _vp5_volume(self):
        """VP5: 音量键调整,MUSIC音量值应变化"""
        Step("步骤6: 调整音量")
        before = self.audio.get_music_volume()
        if before is None:
            MESSAGE("[VP5] 无法读取MUSIC音量")
            return False

        # 已到最大音量时先降一级,保证有上升空间
        if before >= 15:
            self.driver.press_key(KeyCode.VOLUME_DOWN)
            self.driver.wait(1)
            before = self.audio.get_music_volume()
            if before is None:
                return False

        self.driver.press_key(KeyCode.VOLUME_UP)
        self.driver.wait(1)
        after_up = self.audio.get_music_volume()

        self.driver.press_key(KeyCode.VOLUME_DOWN)
        self.driver.wait(1)
        after_down = self.audio.get_music_volume()

        MESSAGE(f"[VP5] 音量: 初始={before}, 加={after_up}, 减={after_down}")
        return after_up == before + 1 and after_down == before

    def _vp6_switch_song(self):
        """VP6: 上/下一首切换,歌曲名变化且流保持STARTED"""
        Step("步骤7: 切换上一首/下一首")
        self._open_player_page()
        self._ensure_playing()
        title_before = self._get_song_title()

        next_btn = self._find_component_retry("next_imagebutton2")
        if not next_btn:
            MESSAGE("[VP6] 未找到下一首按钮")
            return False
        next_btn.click()
        self.driver.wait(4)
        title_next = self._get_song_title()
        status_next = self.audio.get_render_stream_status()
        MESSAGE(f"[VP6] 下一首: {title_before} -> {title_next}, 流状态={status_next}")

        prev_btn = self._find_component_retry("pre_imagebutton")
        if not prev_btn:
            MESSAGE("[VP6] 未找到上一首按钮")
            return False
        prev_btn.click()
        self.driver.wait(4)
        title_prev = self._get_song_title()
        status_prev = self.audio.get_render_stream_status()
        MESSAGE(f"[VP6] 上一首: {title_next} -> {title_prev}, 流状态={status_prev}")

        switched = bool(title_before and title_next and title_prev
                        and title_next != title_before and title_prev != title_next)
        return switched and status_next == "STARTED" and status_prev == "STARTED"

    def _ensure_paused(self):
        """确保处于暂停态,返回是否成功"""
        if self.audio.get_render_stream_status() == "PAUSED":
            return True
        self._open_player_page()
        play_btn = self._find_component_retry("play_button_layout")
        if not play_btn:
            return False
        play_btn.click()
        return self._wait_stream_status("PAUSED")

    def _ensure_playing(self):
        """确保处于播放态"""
        if self.audio.get_render_stream_status() == "STARTED":
            return True
        self._open_player_page()
        play_btn = self._find_component_retry("play_button_layout")
        if not play_btn:
            return False
        play_btn.click()
        return self._wait_stream_status("STARTED")

    def _has_promo_popup(self):
        """判断当前是否有活动弹窗(会遮挡底部tab和歌曲列表)"""
        for text in PROMO_POPUP_TEXTS:
            if self.driver.find_component(BY.text(text)):
                return True
        return False

    def _dismiss_promo_popup(self):
        """关闭活动弹窗:优先点关闭按钮,兜底按返回键"""
        for _ in range(2):
            if not self._has_promo_popup():
                return
            closed = False
            for text in POPUP_CLOSE_TEXTS:
                btn = self.driver.find_component(BY.text(text))
                if not btn:
                    continue
                try:
                    btn.click()
                    closed = True
                    self.driver.wait(1)
                    break
                except Exception as e:
                    MESSAGE(f"[弹窗] 点击'{text}'异常: {e}")
            if not closed:
                MESSAGE("[弹窗] 未找到关闭按钮,按返回键关闭活动弹窗")
                self.driver.press_back()
                self.driver.wait(1)

    def _switch_to_home(self):
        """切换到首页并确认;活动弹窗遮挡底部tab时先关闭弹窗"""
        for _ in range(3):
            if self.driver.find_component(BY.key("SlideImageCard.Text.name")):
                return True
            self._dismiss_promo_popup()
            home_tab = self.driver.find_component(BY.text("首页"))
            if home_tab:
                try:
                    home_tab.click()
                except Exception as e:
                    MESSAGE(f"[首页] 点击首页tab异常: {e}")
                self.driver.wait(3)
            if (self.driver.find_component(BY.key("SlideImageCard.Text.name"))
                    and not self.driver.find_component(BY.key("paf_mine_user_name"))):
                return True
        return bool(self.driver.find_component(BY.key("SlideImageCard.Text.name")))

    def _find_component_retry(self, key, retries=3, interval=1):
        """按key查找组件,失败时重试(UI渲染/切换存在延迟)"""
        for _ in range(retries):
            comp = self.driver.find_component(BY.key(key))
            if comp:
                return comp
            self.driver.wait(interval)
        return None

    def _wait_stream_status(self, expected, timeout=8):
        """轮询等待RENDER流达到期望状态"""
        deadline = time.time() + timeout
        while time.time() < deadline:
            if self.audio.get_render_stream_status() == expected:
                return True
            self.driver.wait(1)
        return False

    def _get_playtime(self):
        """读取播放器当前播放时间文本(如 01:23)"""
        comp = self.driver.find_component(BY.key("playtime_text"))
        if not comp:
            return None
        try:
            text = comp.getText()
        except Exception:
            return None
        if text and re.match(r"^\d{2}:\d{2}$", text.strip()):
            return text.strip()
        return None

    def _get_song_title(self):
        """读取播放器当前歌曲名"""
        comp = self.driver.find_component(BY.key("song_name_text"))
        if not comp:
            return None
        try:
            return comp.getText()
        except Exception:
            return None
