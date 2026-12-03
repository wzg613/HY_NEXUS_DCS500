# Instructions

- Following Playwright test failed.
- Explain why, be concise, respect Playwright best practices.
- Provide a snippet of code with the fix, if possible.

# Test info

- Name: platform.spec.ts >> 平台：登录→工程→编译→下载→在线值
- Location: e2e/platform.spec.ts:3:1

# Error details

```
Error: expect(received).toBeTruthy()

Received: false
```

# Page snapshot

```yaml
- generic [active] [ref=e1]:
  - generic [ref=e3]:
    - banner [ref=e4]:
      - generic [ref=e5]:
        - generic [ref=e6]: "N"
        - generic [ref=e7]: NEXUS DCS
        - generic [ref=e8]: ENGINEERING 0.2.5
      - navigation [ref=e9]:
        - button "文件" [ref=e10] [cursor=pointer]
        - button "编辑" [ref=e11] [cursor=pointer]
        - button "视图" [ref=e12] [cursor=pointer]
        - button "在线" [ref=e13] [cursor=pointer]
        - button "工具" [ref=e14] [cursor=pointer]
      - button "登录" [ref=e15] [cursor=pointer]
      - button "返回控制器工程站" [ref=e16] [cursor=pointer]
    - generic [ref=e17]:
      - generic [ref=e18]:
        - generic [ref=e19]: 项目
        - button "新建项目" [ref=e20] [cursor=pointer]
        - button "导入" [ref=e21] [cursor=pointer]
        - button "导出" [ref=e22] [cursor=pointer]
      - generic [ref=e23]:
        - generic [ref=e24]: 编辑
        - button "新建 POU" [ref=e25] [cursor=pointer]
        - button "保存" [ref=e26] [cursor=pointer]
      - generic [ref=e27]:
        - generic [ref=e28]: 构建
        - button "编译项目" [ref=e29] [cursor=pointer]
        - button "下载 .nsc" [ref=e30] [cursor=pointer]
        - button "下载到控制器" [ref=e31] [cursor=pointer]
      - generic [ref=e32]:
        - generic [ref=e33]: 管理
        - button "版本" [ref=e34] [cursor=pointer]
        - button "库" [ref=e35] [cursor=pointer]
        - button "设置" [ref=e36] [cursor=pointer]
        - button "许可" [ref=e37] [cursor=pointer]
        - button "运行诊断" [ref=e38] [cursor=pointer]
      - generic [ref=e39]: "下载失败：Post \"http://192.168.1.5:8099/ctrl/program/load\": dial tcp 192.168.1.5:8099: connect: no route to host"
    - generic [ref=e40]:
      - complementary [ref=e41]:
        - generic [ref=e42]:
          - text: 项目
          - generic [ref=e43]: "4"
          - button "‹" [ref=e44] [cursor=pointer]
        - list [ref=e46]:
          - listitem [ref=e47] [cursor=pointer]:
            - generic [ref=e48]:
              - generic [ref=e49]: ▾
              - generic [ref=e50]: ▣
              - generic [ref=e51]: demo
            - generic [ref=e52]:
              - generic [ref=e53]:
                - generic [ref=e54]: ▾ 设备
                - generic [ref=e55]: "1"
                - button "＋" [ref=e56]
              - generic [ref=e57]:
                - generic [ref=e58]: ◈
                - generic [ref=e59]: PLC1-EDIT
                - generic [ref=e60]: modbus-tcp
                - button "▤" [ref=e61]
                - button "×" [ref=e62]
              - generic [ref=e63]:
                - generic [ref=e64]: ▾ POU
                - generic [ref=e65]: "1"
              - generic [ref=e66]:
                - generic [ref=e67]: ▤
                - generic [ref=e68]: Main
                - generic [ref=e69]: PROGRAM
              - generic [ref=e70]:
                - generic [ref=e71]: ▾ 任务
                - generic [ref=e72]: "1"
                - button "＋" [ref=e73]
              - generic [ref=e74]:
                - generic [ref=e75]: ◷
                - generic [ref=e76]: MainTask
                - generic [ref=e77]: 100ms
              - generic [ref=e78]:
                - generic [ref=e79]: ▾ 全局标签
                - generic [ref=e80]: "1"
                - button "＋" [ref=e81]
              - generic [ref=e82]:
                - generic [ref=e83]: "#"
                - generic [ref=e84]: Start
                - generic [ref=e85]: BOOL
          - listitem [ref=e86] [cursor=pointer]:
            - generic [ref=e87]:
              - generic [ref=e88]: ▸
              - generic [ref=e89]: ▣
              - generic [ref=e90]: imported-demo
          - listitem [ref=e91] [cursor=pointer]:
            - generic [ref=e92]:
              - generic [ref=e93]: ▸
              - generic [ref=e94]: ▣
              - generic [ref=e95]: demo (restored)
          - listitem [ref=e96] [cursor=pointer]:
            - generic [ref=e97]:
              - generic [ref=e98]: ▸
              - generic [ref=e99]: ▣
              - generic [ref=e100]: demo (restored)
      - generic [ref=e102]:
        - generic [ref=e104] [cursor=pointer]:
          - generic [ref=e105]:
            - text: Main
            - emphasis [ref=e106]: "[PROGRAM]"
          - button "×" [ref=e107]
        - code [ref=e112]:
          - generic [ref=e113]:
            - generic [aria-hidden] [ref=e115]:
              - generic [ref=e116]: "1"
              - generic [ref=e119]:
                - generic [ref=e120] [cursor=pointer]: 
                - generic [ref=e121]: "2"
              - generic [ref=e122]: "3"
              - generic [ref=e124]: "4"
              - generic [ref=e126]: "5"
              - generic [ref=e128]:
                - generic [ref=e129] [cursor=pointer]: 
                - generic [ref=e130]: "6"
              - generic [ref=e131]: "7"
              - generic [ref=e133]: "8"
              - generic [ref=e135]:
                - generic [ref=e136] [cursor=pointer]: 
                - generic [ref=e137]: "9"
              - generic [ref=e138]: "10"
              - generic [ref=e140]: "11"
              - generic [ref=e142]: "12"
              - generic [ref=e144]: "13"
            - generic [aria-hidden] [ref=e165]:
              - generic [ref=e166]: PROGRAM Main
              - generic [ref=e168]: VAR_INPUT
              - generic [ref=e170]: "x : REAL;"
              - generic [ref=e172]: "z : REAL;"
              - generic [ref=e174]: END_VAR
              - generic [ref=e176]: VAR_OUTPUT
              - generic [ref=e178]: "y : REAL;"
              - generic [ref=e180]: END_VAR
              - generic [ref=e182]: VAR
              - generic [ref=e184]: "count : DINT;"
              - generic [ref=e186]: END_VAR
              - generic [ref=e188]: y := x + z + 2.0;
              - generic [ref=e190]: END_PROGRAM
            - textbox "Editor content" [ref=e193]
        - generic [ref=e194]:
          - generic [ref=e195]:
            - button "编译消息 0" [ref=e196] [cursor=pointer]
            - button "诊断 0" [ref=e197] [cursor=pointer]
            - button "在线值" [ref=e198] [cursor=pointer]
            - generic [ref=e199]: 控制器离线 · 1.5s
            - button "▾" [ref=e200] [cursor=pointer]
          - generic [ref=e201]: 编译后在此显示消息
      - complementary [ref=e205]:
        - generic [ref=e206]:
          - button "属性" [ref=e208] [cursor=pointer]
          - button "变量" [ref=e209] [cursor=pointer]
          - button "›" [ref=e210] [cursor=pointer]
        - generic [ref=e212]:
          - generic [ref=e213]:
            - button "+ 变量" [ref=e214] [cursor=pointer]
            - button "保存变量表" [ref=e215] [cursor=pointer]
          - table [ref=e217]:
            - rowgroup [ref=e218]:
              - row [ref=e219]:
                - columnheader "名称" [ref=e220]
                - columnheader "类型" [ref=e221]
                - columnheader "作用域" [ref=e222]
                - columnheader "绑定/来源" [ref=e223]
                - columnheader "目标" [ref=e224]
                - columnheader "值" [ref=e225]
                - columnheader "初值" [ref=e226]
                - columnheader "注释" [ref=e227]
                - columnheader "R" [ref=e228]
                - columnheader [ref=e229]
            - rowgroup [ref=e230]:
              - row [ref=e231]:
                - cell [ref=e232]:
                  - textbox [ref=e233]: x
                - cell "REAL" [ref=e234]:
                  - combobox [ref=e235]:
                    - option "BOOL"
                    - option "INT"
                    - option "DINT"
                    - option "REAL" [selected]
                    - option "LREAL"
                    - option "TIME"
                    - option "STRING"
                - cell "VAR_INPUT" [ref=e236]:
                  - combobox [ref=e237]:
                    - option "VAR_INPUT" [selected]
                    - option "VAR_OUTPUT"
                    - option "VAR_IN_OUT"
                    - option "VAR"
                - cell "AO0" [ref=e238]:
                  - combobox [ref=e239]:
                    - option "—"
                    - option "AI0"
                    - option "AI1"
                    - option "AI2"
                    - option "AI3"
                    - option "AI4"
                    - option "AI5"
                    - option "AI6"
                    - option "AI7"
                    - option "AO0" [selected]
                    - option "AO1"
                    - option "AO2"
                    - option "AO3"
                    - option "AO4"
                    - option "AO5"
                    - option "AO6"
                    - option "AO7"
                    - option "PLC1-EDIT.temp"
                    - option "PLC1-EDIT.src"
                - cell "—" [ref=e240]:
                  - combobox [ref=e241]:
                    - option "—" [selected]
                    - option "AO0"
                    - option "AO1"
                    - option "AO2"
                    - option "AO3"
                    - option "AO4"
                    - option "AO5"
                    - option "AO6"
                    - option "AO7"
                - cell "-" [ref=e242]
                - cell [ref=e243]:
                  - textbox [ref=e244]
                - cell [ref=e245]:
                  - textbox [ref=e246]
                - cell [ref=e247]:
                  - checkbox [ref=e248]
                - cell [ref=e249]:
                  - button "×" [ref=e250] [cursor=pointer]
              - row [ref=e251]:
                - cell [ref=e252]:
                  - textbox [ref=e253]: z
                - cell "REAL" [ref=e254]:
                  - combobox [ref=e255]:
                    - option "BOOL"
                    - option "INT"
                    - option "DINT"
                    - option "REAL" [selected]
                    - option "LREAL"
                    - option "TIME"
                    - option "STRING"
                - cell "VAR_INPUT" [ref=e256]:
                  - combobox [ref=e257]:
                    - option "VAR_INPUT" [selected]
                    - option "VAR_OUTPUT"
                    - option "VAR_IN_OUT"
                    - option "VAR"
                - cell "AO2" [ref=e258]:
                  - combobox [ref=e259]:
                    - option "—"
                    - option "AI0"
                    - option "AI1"
                    - option "AI2"
                    - option "AI3"
                    - option "AI4"
                    - option "AI5"
                    - option "AI6"
                    - option "AI7"
                    - option "AO0"
                    - option "AO1"
                    - option "AO2" [selected]
                    - option "AO3"
                    - option "AO4"
                    - option "AO5"
                    - option "AO6"
                    - option "AO7"
                    - option "PLC1-EDIT.temp"
                    - option "PLC1-EDIT.src"
                - cell "—" [ref=e260]:
                  - combobox [ref=e261]:
                    - option "—" [selected]
                    - option "AO0"
                    - option "AO1"
                    - option "AO2"
                    - option "AO3"
                    - option "AO4"
                    - option "AO5"
                    - option "AO6"
                    - option "AO7"
                - cell "-" [ref=e262]
                - cell [ref=e263]:
                  - textbox [ref=e264]
                - cell [ref=e265]:
                  - textbox [ref=e266]
                - cell [ref=e267]:
                  - checkbox [ref=e268]
                - cell [ref=e269]:
                  - button "×" [ref=e270] [cursor=pointer]
              - row [ref=e271]:
                - cell [ref=e272]:
                  - textbox [ref=e273]: "y"
                - cell "REAL" [ref=e274]:
                  - combobox [ref=e275]:
                    - option "BOOL"
                    - option "INT"
                    - option "DINT"
                    - option "REAL" [selected]
                    - option "LREAL"
                    - option "TIME"
                    - option "STRING"
                - cell "VAR_OUTPUT" [ref=e276]:
                  - combobox [ref=e277]:
                    - option "VAR_INPUT"
                    - option "VAR_OUTPUT" [selected]
                    - option "VAR_IN_OUT"
                    - option "VAR"
                - cell "AO1" [ref=e278]:
                  - combobox [ref=e279]:
                    - option "—"
                    - option "AI0"
                    - option "AI1"
                    - option "AI2"
                    - option "AI3"
                    - option "AI4"
                    - option "AI5"
                    - option "AI6"
                    - option "AI7"
                    - option "AO0"
                    - option "AO1" [selected]
                    - option "AO2"
                    - option "AO3"
                    - option "AO4"
                    - option "AO5"
                    - option "AO6"
                    - option "AO7"
                    - option "PLC1-EDIT.temp"
                    - option "PLC1-EDIT.src"
                - cell "—" [ref=e280]:
                  - combobox [disabled] [ref=e281]:
                    - option "—" [selected]
                    - option "AO0"
                    - option "AO1"
                    - option "AO2"
                    - option "AO3"
                    - option "AO4"
                    - option "AO5"
                    - option "AO6"
                    - option "AO7"
                - cell "-" [ref=e282]
                - cell [ref=e283]:
                  - textbox [ref=e284]
                - cell [ref=e285]:
                  - textbox [ref=e286]
                - cell [ref=e287]:
                  - checkbox [ref=e288]
                - cell [ref=e289]:
                  - button "×" [ref=e290] [cursor=pointer]
              - row [ref=e291]:
                - cell [ref=e292]:
                  - textbox [ref=e293]: count
                - cell "DINT" [ref=e294]:
                  - combobox [ref=e295]:
                    - option "BOOL"
                    - option "INT"
                    - option "DINT" [selected]
                    - option "REAL"
                    - option "LREAL"
                    - option "TIME"
                    - option "STRING"
                - cell "VAR" [ref=e296]:
                  - combobox [ref=e297]:
                    - option "VAR_INPUT"
                    - option "VAR_OUTPUT"
                    - option "VAR_IN_OUT"
                    - option "VAR" [selected]
                - cell "—" [ref=e298]:
                  - combobox [ref=e299]:
                    - option "—" [selected]
                    - option "AI0"
                    - option "AI1"
                    - option "AI2"
                    - option "AI3"
                    - option "AI4"
                    - option "AI5"
                    - option "AI6"
                    - option "AI7"
                    - option "AO0"
                    - option "AO1"
                    - option "AO2"
                    - option "AO3"
                    - option "AO4"
                    - option "AO5"
                    - option "AO6"
                    - option "AO7"
                    - option "PLC1-EDIT.temp"
                    - option "PLC1-EDIT.src"
                - cell "—" [ref=e300]:
                  - combobox [disabled] [ref=e301]:
                    - option "—" [selected]
                    - option "AO0"
                    - option "AO1"
                    - option "AO2"
                    - option "AO3"
                    - option "AO4"
                    - option "AO5"
                    - option "AO6"
                    - option "AO7"
                - cell "-" [ref=e302]
                - cell [ref=e303]:
                  - textbox [ref=e304]
                - cell [ref=e305]:
                  - textbox [ref=e306]
                - cell [ref=e307]:
                  - checkbox [ref=e308]
                - cell [ref=e309]:
                  - button "×" [ref=e310] [cursor=pointer]
    - contentinfo [ref=e311]:
      - generic [ref=e313]: 控制器离线
      - generic [ref=e314]: 周期 1.5s
      - generic [ref=e315]: "|"
      - generic [ref=e316]: demo
      - generic [ref=e317]: Main [PROGRAM]
      - generic [ref=e318]: 本地模式
      - generic [ref=e319]: v0.2.5
      - generic [ref=e320]: http://127.0.0.1:8086
  - generic [ref=e321]:
    - alert
    - alert
```

# Test source

```ts
  1  | import { expect, test } from '@playwright/test';
  2  | 
  3  | test('平台：登录→工程→编译→下载→在线值', async ({ page }) => {
  4  |   await page.goto('/');
  5  |   await page.locator('input[type="password"]').fill('Nexus@Scada2026');
  6  |   await page.getByRole('button', { name: '登录' }).click();
  7  |   await page.getByRole('button', { name: '平台模式' }).click();
  8  | 
  9  |   await page.locator('.tree-row.project', { hasText: 'demo' }).first().click();
  10 |   await expect(page.getByText('PROGRAM Main')).toBeVisible({ timeout: 15000 });
  11 | 
  12 |   await page.getByRole('button', { name: '编译项目' }).click();
  13 |   await expect(page.getByText(/编译成功|编译通过|已编译/).first()).toBeVisible({ timeout: 15000 });
  14 | 
  15 |   const download = page.waitForResponse((r) => r.url().includes('/download') && r.request().method() === 'POST');
  16 |   await page.getByRole('button', { name: '下载到控制器' }).click();
  17 |   const res = await download;
> 18 |   expect(res.ok()).toBeTruthy();
     |                    ^ Error: expect(received).toBeTruthy()
  19 |   await expect(page.getByText(/已下载并激活/)).toBeVisible({ timeout: 15000 });
  20 | 
  21 |   await expect(page.locator('td').filter({ hasText: /^\d+\.\d{3}$/ }).first()).toBeVisible({ timeout: 20000 });
  22 |   await expect(page.getByText('unreachable')).toHaveCount(0);
  23 |   await expect(page.getByText('PLC1-EDIT', { exact: true })).toBeVisible();
  24 |   await page.screenshot({ path: 'test-results/platform-e2e.png', fullPage: true });
  25 | });
  26 | 
```