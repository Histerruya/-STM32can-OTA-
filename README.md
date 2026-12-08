# STM32 CAN Bootloader

基于两块 STM32F103C8T6（64 KB Flash / 20 KB RAM）的有线固件升级项目，使用 STM32 HAL、Keil MDK / ARM Compiler 5。

电脑串口助手 → B 板 UART DMA 环形缓冲 → CAN → A 板 W25Q64 暂存 → CRC 校验 → EEPROM 状态记录 → Bootloader 安装内部 App。

这是有线升级，不含无线通信。CRC用于检测数据错误，不是数字签名或身份认证。

## 工程目录

| 目录 | 用途 | 内部Flash起始地址 |
|---|---|---|
| OTA_BOOT | A板接收、安装和跳转Bootloader | 0x08000000 |
| OTA_BOOT_B | B板最小跳转Bootloader | 0x08000000 |
| OTA_FILE16_B | B板串口到CAN转发应用 | 0x08004000 |
| OTA_APP | A板示例App，PC13每200ms翻转 | 0x08004000 |
| OTA_FILE16_A | A板独立接收实验工程，也提供Boot复用的源文件 | 0x08004000 |
| firmware | 编译后的HEX及示例升级包 | 见文件名称 |

FILE16名称保留自16字节实验阶段，当前支持最大49152字节固件。正常部署不需要烧录OTA_FILE16_A。
OTA_BOOT直接引用OTA_FILE16_A的公共模块，OTA_BOOT_B复用OTA_BOOT的跳转与基础文件，请保留目录关系。

## 硬件与接线

- 两块STM32F103C8T6、两个TJA1050 CAN收发器、ST-Link。
- A连接W25Q64和AT24C02。B连接电脑USB转串口。
- 两板CAN均使用PA11 RX、PA12 TX，500 kbit/s，CANH/CANL对应连接、共地，两端使用120Ω终端电阻。
- TJA1050按其模块要求供电；STM32信号为3.3V，连接前核对模块电平兼容性。

| A板外设 | 引脚 |
|---|---|
| W25Q64 CS/SCK/MISO/MOSI | PA4/PA5/PA6/PA7，3.3V |
| AT24C02 SCL/SDA | PB6/PB7，3.3V，外部上拉；地址脚接地，允许写入 |
| 串口日志TX/RX | PA9/PA10，115200 8N1 |
| 升级入口 | PA0，内部上拉；复位时接地进入接收模式 |
| LED | PC13 |

B的USART1同样使用PA9 TX、PA10 RX，9600 8N1，无流控。USB串口TX接板子RX，RX接板子TX。
BOOT0保持0。PA0是A的自定义软件入口，不是BOOT0。仅改变PA0不会立即切换模式，需要复位A。

## 编译

已使用Keil uVision5、ARM Compiler 5.06 update 5验证。HAL/CMSIS源文件及所需I2C驱动包含在仓库内，工程不依赖个人CubeMX目录。

打开各目录MDK-ARM下的uvprojx：Boot、Boot_B、App使用OTA_LED.uvprojx，A/B实验工程使用对应OTA_FILE16_A/B.uvprojx。
本发布版移除了说明性代码注释和CubeMX USER CODE标记，保留第三方版权/许可证声明。请直接使用Keil工程，不要将CubeMX重新生成当成无损操作。

## 从空白板开始使用

1. A的PA0接GND，BOOT0=0，用ST-Link烧录firmware/a_boot.hex。
2. B的BOOT0=0，烧录firmware/b_boot.hex，再烧录firmware/b_bridge.hex。选择Erase Sectors，避免第二次下载擦除B的Boot。
3. 复位两板。B串口9600 8N1，看到B READY后，以原始二进制单次发送firmware/app.ota；不发送U、不追加回车换行、不使用循环发送。
4. 等B显示STAGED。A的W25Q64此时保存完整固件，尚未安装到内部App。
5. 断开A的PA0接地并复位A。A串口115200应显示INSTALLING APP、INSTALL PASS、JUMP APP，随后APP: RUNNING。
6. 再复位A，应直接JUMP APP，不重复安装。PC13每200ms翻转。

只有一个串口适配器时，在A/B之间移接查看日志，不要把两个发送引脚短接。
A与B的Boot不同，不能把a_boot.hex当成B的Boot。

## 将自己的bin转换成ota

App须按0x08004000链接，IROM1大小0xC000，向量表偏移0x4000。打包不会重新定位机器码。

在仓库根目录打开PowerShell：

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\OTA_FILE16_B\send_firmware.ps1" -FilePath ".\your_app.bin" -OutputFile ".\firmware\your_app.ota"
~~~

只转换bin不需要Keil；输入axf时，通过-FromElf指定本机fromelf.exe完整路径，或把它加入PATH。
已有同名输出默认不覆盖；需要替换时添加-Force。-SelfTest执行打包格式、CRC、边界和坏包检查；-Corrupt生成故意破坏整文件CRC的测试包。
脚本只离线生成文件，不连接COM口。生成后仍由普通串口助手发送ota。

## 分区与状态

内部Boot：0x08000000..0x08003FFF（16KB）；内部App：0x08004000..0x0800FFFF（48KB）。
W25Q64暂存：0x007F0000..0x007FBFFF（48KB）。AT24C02记录：0x00..0x0F（16字节）。

PENDING(1) → SAVED(2) → INSTALLING(4) → INSTALLED(3)。
先保存PENDING才允许覆盖外部暂存；外部整文件CRC通过才保存SAVED；先保存INSTALLING才擦内部App；内部CRC通过才保存INSTALLED。
正常启动时，INSTALLED且内部向量/CRC正确则直接跳App。需要安装或重装时才重新检查外部镜像。
PENDING或无效记录停留CAN恢复模式。安装中断且INSTALLING记录和外部镜像仍有效时，可整份重新安装。
单份EEPROM记录不是原子更新；记录损坏可能需要重新发送。没有旧版本回滚、数字签名、防降级或App试运行确认机制。

## 升级包格式

所有多字节整数低字节在前。CRC16参数：初值FFFF、多项式1021、不反射、无末尾异或。

| 包头偏移 | 内容 |
|---|---|
| 0..3 | OTAP（4F 54 41 50） |
| 4 / 5 | 格式版本1 / 保留0 |
| 6..7 | 原始固件长度，1..49152 |
| 8..9 | 原始固件CRC16 |
| 10..13 | App目标地址0x08004000 |
| 14..15 | 前14字节CRC16 |

包体为每块最多240字节固件，紧跟该块2字节CRC，最后一块按实际剩余长度。
整包长度=16+固件长度+2×向上取整(固件长度/240)。传输可接受短数据，安装还要求合法的MSP和复位入口。

## CAN协议

标准ID、数据帧、DLC=8；token标识本轮传输，sequence从0递增。硬件发送成功不代表应用保存成功。

| ID | 方向 | 数据区 |
|---|---|---|
| 200 START | B→A | 3,token,len低,len高,CRC低,CRC高,0,0 |
| 204 READY | A→B | token,result,0,0,0,0,0,0 |
| 201 DATA | B→A | token,seq低,seq高,最多5字节固件 |
| 202 ACK | A→B | token,result,seq低,seq高,0,0,0,0 |
| 203 RESULT | A→B | token,result,末帧seq低,末帧seq高,0,0,0,0 |
| 205 ABORT | B→A | token,0,0,0,0,0,0,0 |

result=0为成功。每DATA等待ACK；块边界先写外部Flash并读回再ACK，普通ACK可能仅表示进入RAM。RESULT才表示整文件CRC和SAVED成功，不代表内部安装完成。
最后不足5字节补0，A按总长度忽略填充。当前没有应用层自动重传，错误后停止电脑发送、复位B并重发整包。
B使用8192字节DMA循环缓冲，9600用于保留处理余量；提升速率前应验证最坏积压。

## 验证记录

去注释前后，四个原工程的HEX逐字节一致；全部0错误0警告。
A Boot占Flash15396字节，距16KB上限余988字节；A实验13500字节；B应用9652字节；示例App3788字节。
示例app.ota共3836字节，固件CRC DD91。打包脚本自检通过。
项目作者已验证原硬件链路的接收、安装及复位跳转。本发布整理未再次烧录；新增B最小Boot通过编译，尚待硬件验证。

## 第三方许可

STM32 HAL、CMSIS与启动文件保留其版权和许可证，详见各Drivers目录中的LICENSE.txt及文件头。公开上传不改变这些许可。
本次没有另行指定项目自有代码的开源许可证。
