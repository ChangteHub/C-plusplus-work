# Ubuntu 服务器部署

本目录提供 Ubuntu 24.04 的 systemd 和 Nginx 配置。C++ 服务监听 `127.0.0.1:18080`，Nginx 通过 HTTPS 提供页面和 API；业务数据以 5 个 `.txt` 文件保存在 `/var/lib/school-personnel/`。域名模板使用 `swustmarket.xyz`，迁移服务器时需修改域名和证书路径。

2026 年 12 月 1 日，原阿里云实例（47.108.214.233）过期停机，系统迁移至华为云实例（1.95.214.220），替换原 Paiju Staging 测试站，根域名 `swustmarket.xyz`、`www.swustmarket.xyz` 与 `huawei.swustmarket.xyz` 的 DNS 已全部指向华为云，线上地址为 [https://swustmarket.xyz](https://swustmarket.xyz)，三个域名由同一证书覆盖并续期演练通过。当前部署的站点配置见 `nginx.huawei.https.conf`；新实例使用全新文本数据目录，管理员凭据只保存在服务器 `/etc/school-personnel/environment`（权限 0600）。

2026 年 12 月 7 日发布文本文件存储版本：Web 后端由 SQLite 改为 people/accounts/sessions/courses/grades 五个 `.txt` 文件，删除 SQLite 依赖；数据导出也改为 `export.txt` 文本备份（人员/账号/课程/成绩分节），不再生成 JSON 文件。HTTP 接口、前端页面、权限模型和控制台程序保持不变。发布前将旧 school.db 归档到 `/var/backups/school-personnel/`，新数据目录为空；16 组接口回归、7 组作业验收、控制台测试与模型断言全部通过。

同日按用户要求清理了该服务器上的其他项目：停用并删除 SmartLife AI（systemd 服务、`/opt/smartlife-ai`、`/var/www/smartlife-ai` 与 nginx 默认站点），删除 Paiju Staging 的全部残留（服务及 drop-in、`/opt/paiju-staging`、nginx 配置、系统用户、`paiju_staging` 数据库与静态资源目录），随后停用仅被 Paiju 使用的 PostgreSQL。清理未保留备份；`/var/www/paiju-acme` 因用于三个域名的证书 ACME 验证而保留。当前服务器仅运行 nginx 与本服务，IP 访问 80 端口自动 301 跳转到 https://swustmarket.xyz，IP 直连 443 无 SNI 握手被拒绝。

2026 年 10 月 11 日首次部署到 [https://swustmarket.xyz](https://swustmarket.xyz)，公网验证完成。后端、Nginx 和 `certbot.timer` 均已启用开机启动；证书模拟续期通过，续期后的 Nginx reload 钩子也已运行验证。首次部署的空数据库备份位于 `/var/backups/school-personnel/school-20261011-initial.db`。

同日此前已发布教师、行政人员、学生、普通工作者四类人员版本，当时发布目录为 `/opt/school-personnel/releases/20261011-four-types`。Windows 和 Ubuntu 的 16 组接口测试及控制台测试均通过。更新前后数据库备份分别为 `/var/backups/school-personnel/school-20261011-before-four-types.db` 和 `/var/backups/school-personnel/school-20261011-after-four-types.db`；原有人员记录经逐字段比对保留，公网新增类别的验证记录已删除。网站账号和密码保持原配置。

2026 年 10 月 11 日已完成个人账号、研究生及课程成绩版本发布。当前目录为 /opt/school-personnel/releases/20261011-academic，程序源码提交为 03addf08bc9d6cae29ce78a9d3dd192360b3ffb7。Ubuntu 上 CMake Release 编译、CTest 模型断言、16 组接口回归、7 组新增验收和控制台测试全部通过。

2026 年 11 月 14 日已发布实验知识点版本。当前目录为 /opt/school-personnel/releases/20261114-lab-knowledge，程序源码提交为 9ee0e3e57feb166f80dd6b3141627b0a3309fcf3。Ubuntu 上 CMake Release 编译、CTest 模型断言、16 组接口回归、7 组新增验收和控制台测试全部通过。本次新增 this 指针示例、Grade 前置后置 ++/-- 运算符与 inRange 函数模板，人员年龄与成绩校验改由模板实现，行为保持不变；模型测试增加对应断言。发布前备份 /var/backups/school-personnel/school-20261114-before-lab.db，发布后备份 /var/backups/school-personnel/school-20261114-after-lab.db。发布后核验 people 3 条、accounts 2 条记录逐条保留，公网登录页 200、未认证 API 401、HTTP 308 跳转 HTTPS。旧版本 20261011-academic 保留用于回退。

公网 HTTPS 验收通过：公开登录页、业务接口认证、Secure/HttpOnly/SameSite Cookie、个人开户、研究生字段、授课权限、并列排名、完整文件导出、跨站请求拒绝，以及重启后账号、课程、成绩和有效个人会话保存。重启过程中 Nginx 可短暂返回 502，验收会等待后端恢复就绪。临时 QAAC_20261011_ 记录已清理，原有 1 条人员记录逐字段保留，正式账号/课程/成绩新增表均为空；实际使用时由管理员录入课程和成绩。

发布前备份 /var/backups/school-personnel/school-20261011-before-academic.db，发布后备份 /var/backups/school-personnel/school-20261011-after-academic.db，完整性检查通过。网站管理员账号密码和环境配置保持原样，后端与 Nginx 继续启用，certbot.timer 保持已有配置。旧发布目录保留用于回退，若录入研究生或账号课程数据后回退，需按完整数据库备份处理。

## 目录与服务

| 路径 | 用途 |
| --- | --- |
| `/opt/school-personnel/releases/<版本>/` | 每次发布的源码、前端和 Linux 编译产物 |
| `/opt/school-personnel/current` | 当前版本的符号链接 |
| `/var/lib/school-personnel/` | 正式数据目录：people/accounts/sessions/courses/grades.txt |
| `/etc/school-personnel/environment` | 后端环境配置，root 所有、权限 `0600` |
| `/etc/systemd/system/school-personnel.service` | 后端开机启动与故障重启 |
| `/etc/nginx/sites-available/school-personnel.conf` | 网站反向代理配置 |
| `/var/www/school-personnel-acme` | HTTPS 证书验证目录 |
| `/etc/letsencrypt/live/swustmarket.xyz/` | 证书和私钥，仅保存在服务器 |

实际密码、私钥和数据库不提交到 Git。网站登录使用独立账号密码；不要将 SSH 密码作为网站密码。

## 首次部署步骤

以下操作由管理员在 Ubuntu 上执行。先检查现有网站和服务，避免覆盖其他项目；宝塔自带的 Nginx 与系统 Nginx 应选择一个运行。本配置针对 `/usr/sbin/nginx` 和 `/etc/nginx`。

1. 安装 `g++`、`cmake`、`make`、`libssl-dev`、`nginx`、`certbot`、`python3`。项目已自带 JSON 和 HTTP 库源码，业务数据保存为 .txt 文件；个人密码与随机令牌通过系统 OpenSSL libcrypto 实现。
2. 将对应 Git 版本的源码放入新的发布目录，执行：

   ```bash
   cmake -S /opt/school-personnel/releases/<版本> \
     -B /opt/school-personnel/releases/<版本>/build-cmake -DCMAKE_BUILD_TYPE=Release
   cmake --build /opt/school-personnel/releases/<版本>/build-cmake -j1
   cd /opt/school-personnel/releases/<版本>
   ctest --test-dir build-cmake --output-on-failure
   python3 tests/test_api.py --server build-cmake/server
   python3 tests/test_academy.py --server build-cmake/server
   python3 tests/test_console.py --console build-cmake/school_system
   ```

3. 创建无登录权限的系统用户 `school-personnel`，将 `/var/lib/school-personnel` 的所有权交给该用户。发布目录保持 root 所有，只允许服务读取和执行。
4. 将 `current` 链接指向已测试的新版本。根据 `environment.example` 创建服务器环境配置，填写独立随机密码并设为 `0600`；不要覆盖已有环境配置或数据库。
5. 安装 `school-personnel.service` 到 `/etc/systemd/system/`，执行：

   ```bash
   systemctl daemon-reload
   systemctl enable --now school-personnel
   curl --fail http://127.0.0.1:18080/api/health
   ```

6. 放行阿里云安全组的 TCP `80` 和 `443`，确认域名 A 记录指向服务器。后端端口 `18080` 只监听本机，无需公网放行。
7. 先安装 `nginx.http.conf` 为网站配置，建立对应 `sites-enabled` 链接，执行 `nginx -t` 后 reload。初始配置只开放证书验证和部署状态，尚不传输网站登录凭据。
8. 获取证书：

   ```bash
   certbot certonly --webroot -w /var/www/school-personnel-acme \
     -d swustmarket.xyz --cert-name swustmarket.xyz --agree-tos \
     --register-unsafely-without-email --non-interactive
   ```

   此方式未登记联系邮箱，证书到期提醒依赖服务器运维；也可使用自己的邮箱替代 `--register-unsafely-without-email`。

9. 用 `nginx.https.conf` 替换初始配置，运行 `nginx -t` 再 reload。将 `renew-nginx.sh` 安装到 `/etc/letsencrypt/renewal-hooks/deploy/school-personnel-nginx.sh`，权限 `0755`，启用 `certbot.timer`。通过 `certbot renew --dry-run` 验证续期。
10. 验证 HTTP 跳转 HTTPS、公开登录页返回 `200`、未登录的 `/api/people` 返回 `401`，以及登录、个人权限、课程成绩和重启保存。网页采用表单及 Cookie 登录；管理员 Basic API 调用仍兼容。Nginx 需转发 Host、Authorization 和 X-Forwarded-Proto，后者用于设置 Secure Cookie 与来源验证。

## 日常运维

```bash
systemctl status school-personnel nginx
journalctl -u school-personnel -n 50 --no-pager
nginx -t
systemctl restart school-personnel
systemctl list-timers certbot.timer
```

修改系统管理员密码时，使用 `sudoedit /etc/school-personnel/environment` 编辑 `SCHOOL_ADMIN_PASSWORD`，保持文件 `0600`，然后重启 `school-personnel`。重启会使旧管理员会话失效。个人密码由本人登录后修改，盐和散列保存在 accounts.txt，修改后本人旧会话全部失效。管理员关闭账号会保留人员和成绩；个人销户会删除本人档案、账号和成绩。

数据备份直接复制数据目录（写入采用临时文件替换，建议短暂停写或停机复制）：

```bash
umask 077
tar -czf /var/backups/school-personnel/school-$(date +%Y%m%d-%H%M%S).tar.gz \
  -C /var/lib/school-personnel people.txt accounts.txt sessions.txt courses.txt grades.txt
```

更新代码时先备份数据目录，将新源码放入新的发布目录，编译并通过测试后更新 `current`，再重启服务。数据目录和环境配置无需随发布复制。

学生与普通工作者版本会将旧版 10 字段人员记录自动补齐为 16 字段，保留原来的教师、行政人员记录。更新前需备份数据目录。旧版程序无法识别 `Student` / `Worker` 记录；添加这两类记录后，不能仅切换回旧程序。若确需回退旧版，需停机恢复更新前的完整数据目录备份，并明确这会恢复到备份时的数据状态；应先额外备份当前数据。

个人账号与课程版本会增加研究方向、导师字段及 accounts、sessions、courses、grades 表。添加研究生后旧程序同样无法识别其类型；回退时必须评估新数据，不能只切换旧二进制。更新前停服务、完整备份，测试后切换 current 并检查健康；健康失败时先停止新服务，再按保留的数据库备份恢复旧库，随后启动旧版本。

管理员可导出 `/api/storage/export`，会在数据目录生成 `export.txt`，仅所有者可读写，包含个人账号盐和密码散列。这是私有业务资料导出，不包含管理员配置密码或令牌，不能放到 web 静态目录或 Git。备份导入未实现，完整恢复使用数据目录备份。UMask=0077 和服务目录权限继续保留。
