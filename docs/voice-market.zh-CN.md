# 连续对话应用助手

长按主操作键或屏幕话筒开启连续对话；松手不结束。再次长按结束，静默30秒自动退出。无AEC的板收听和播报交替。

终端与工具边界见[业务树](business-tree.zh-CN.md)。

## 板型覆盖

选择精确板型后，从该板的 `port.json` 和板级实现核对录放音配置。

| 音频拓扑 | 处理方式与板级差异 |
|---|---|
| ES8311、ES8389、ES8388、ES8374 | 原厂I²C/I²S引脚、地址、MCLK/BCLK来源、功放极性；ES8389保留独立单声道输入和双声道输出 |
| ES8311/ES8389/ES8388/AW88298＋ES7210 | 分离ADC/DAC，保留原厂TDM或标准I²S拓扑、物理麦克风选择和通道掩码，只上传麦克风单声道 |
| ES8156＋ES7243E、ES8311＋ES7243E | 分别接入Box Lite和SenseCAP Watcher的双芯片路径及输入声道 |
| DF-K10 | ES7243E四槽输入与独立I²S扬声器；输入37.5dB增益、输入输出位宽分别配置 |
| 直接I²S与PDM | 麦克风和扬声器的控制器、时钟、左右声道单独配置；不能用芯片型号推测接线 |
| Cardputer / Cardputer Adv | 原版按录放音释放并重建共享GPIO43的控制器；Adv保留codec配置后启动I²S的顺序 |
| ESP-HI / Sensairshuttle | 模拟麦克风ADC与PDM差分扬声器，保留负端反相信号及板级功放 |
| Echo Pyramid | I²C1音频与I²C0背光分离；Si5351外部4.096MHz时钟、STM32扬声器复位、AW87559功放；修正PLL中间乘法溢出 |
| 动态硬件版本 | OTTO沿用启动检测结果，ESP-VoCat按已解析PCB版本选DIN/PA，Mosaico按PCB版本复用物理I²C，太极派精确区分PDM变体 |

`port.json`登记配置和扩展器供电位，实际方法在所选板目录或其共享硬件头中。音频按物理SDA/SCL找到已注册总线，不能直接假定I²C0就是音频总线。总线唯一所有者负责销毁；不接管无法识别引脚的其它总线。扩展器RMW跨句柄加锁，CH32输出更新保留其它位。功放在录音/等待/取消时静音；退出后释放I²S/codec并关闭本轮开启的音频供电。Sparkbot共享背光引脚保持显示；ATK Box3按AW9523真实方向寄存器处理。

MP34DT05系列需要足够PDM时钟，相关Lilygo板以32kHz采集，经有界32-tap FIR降到16kHz。其它路径采用16kHz线协议时钟。固定DMA、160样本播放小块、最多320样本上传，没有整段录音缓存或无界重采样队列。增益、噪声、声学效果和栈水位须在对应硬件校准验收。

锁定上游为小智a78，IDF为`contracts/sdk-lock.json`的release/v6.1提交。硬件配置与codec/电源/时钟来源在`main/voice/UPSTREAM.json`；保留MIT许可和`optional_components/esp_codec_dev`的原许可。部分原厂pin表的引脚事实仅用于板级配置，没有复制其图片、品牌或非必要业务。

## 网络与执行

使用配置的Hub地址和本机设备令牌；先配网、登记到用户，并由运营者配置Hub云语音。只走可信HTTPS/WSS，令牌放Authorization头，不放URL，设备不保存云API密钥。路径为`/api/v1/device/voice`，携带精确`board_type`。原生网络使用ESP-IDF证书包；AT蜂窝板使用已有本地验证TLS传输作为WebSocket父传输，不向自定义上下文调用SSL专用配置接口。ML307在联网时协商921600串口速率，低速探测成功后先确认AT+IPR应答、切换主机再复查，避免115200无法承载PCM及十六进制AT编码的实时吞吐。

线协议为16kHz/16bit单声道PCM，通常20ms一块，边录边传。12KiB任务负责网络和音频，UI继续采样输入；报文、DMA和录音30秒上限保留。墨水屏降低文字刷新频率。关闭/取消/再次按住递增turn，使旧结果、音频和动作失效；屏幕显示后才上报revision，确认绑定ID、版本和SHA。

安装或打开应用前，先关闭语音并最多等待12秒，让TLS、模组独占连接及音频资源释放；超时提示重试，不抢占尚在使用的连接。安装再调用`http_refresh_artifact`复查权限、版本和摘要，沿用原安装器/动态分区/pending/factory交接。打开重新读取安装清单。语音没有卸载工具，原手动空间管理与Base更新保留。

## 验证与复验

按目标板测试录音、播报、连续对话和退出，确认音频控制器和网络资源都能释放。

```sh
bash host_test/run.sh
python3 -m unittest discover -s scripts/tests -v
python3 scripts/validate_base_board_matrix.py
python3 scripts/audit_voice_ports.py --upstream <锁定上游目录> --output <审计.json>
# 先激活锁定IDF，再运行；最多两个构建，不烧录。
python3 scripts/build_voice_matrix.py --resume
python3 scripts/verify_voice_packages.py <精确变体...> --output <包证据.json>
```

