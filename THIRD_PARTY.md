# 第三方源码

为方便 C++ 作业在本地编译，项目包含以下依赖源码，不需要运行时联网下载。

| 依赖 | 版本 | 文件 | 来源与许可 |
| --- | --- | --- | --- |
| cpp-httplib | 0.60.1（项目原有版本） | `backend/httplib.h` | [官方仓库](https://github.com/yhirose/cpp-httplib)，MIT |
| JSON for Modern C++ | 3.12.0 | `backend/json.hpp` | [固定版本源码](https://github.com/nlohmann/json/blob/v3.12.0/single_include/nlohmann/json.hpp)，MIT |

JSON 单头文件下载时的 SHA-256：`aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63`。

个人账号密码派生与随机数使用系统加密库，未复制其实现源码：Windows 链接 BCrypt（系统组件），Ubuntu 链接 OpenSSL libcrypto（需 libssl-dev）。接口依据 [Microsoft BCrypt 文档](https://learn.microsoft.com/en-us/windows/win32/api/bcrypt/nf-bcrypt-bcryptderivekeypbkdf2) 与 [OpenSSL PBKDF2 文档](https://docs.openssl.org/3.5/man3/PKCS5_PBKDF2_HMAC/)。Windows 与 Linux 使用相同参数，测试通过 Python hashlib 校验。

项目不再包含数据库引擎源码，业务数据使用纯文本（.txt）文件保存，由 C++ 标准库文件流读写。第三方 MIT 许可文本保存在 `licenses/`。
