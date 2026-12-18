# LawnForge

> 项目仓库：[github.com/leeguannan/LawnForge](https://github.com/leeguannan/LawnForge)

LawnForge 是一个正在启动中的项目。本仓库目前处于**初始化阶段**：已建立版本控制、基础工程约定与文档骨架，等待架构方案落定后再进入具体的代码实现。

## 项目状态

| 阶段 | 状态 |
| --- | --- |
| 仓库初始化 | 已完成 |
| 架构方案 | 待接收 |
| 代码实现 | 未开始 |
| 测试与发布 | 未开始 |

## 目录结构

```text
LawnForge/
├── .editorconfig       # 统一编辑器格式约定
├── .gitignore          # 忽略规则（系统、编辑器、依赖、构建产物、密钥）
├── README.md           # 项目说明（本文件）
└── docs/               # 项目文档
    └── README.md       # 文档索引与编写约定
```

随着架构方案落地，代码目录、构建脚本与依赖清单将在此基础上补充。

## 开发约定

- **分支模型**：`main` 为主干，保持可发布状态；新功能与修复通过短生命周期分支开发，经验证后合入。
- **提交信息**：遵循 [Conventional Commits](https://www.conventionalcommits.org/)：`<type>(<scope>): <subject>`，常用类型包括 `feat`、`fix`、`docs`、`refactor`、`test`、`chore`、`build`、`ci`。
- **文本格式**：UTF-8、LF 换行；缩进与行宽规则见 `.editorconfig`。
- **敏感信息**：密钥、令牌、本地配置（`.env` 等）一律不入库，配置模板以 `.env.example` 提供。
- **文档同步**：涉及架构、接口或使用方式的改动，须在同一提交或同一合并请求中更新对应文档。

## 本地开发

```bash
# 克隆仓库
git clone https://github.com/leeguannan/LawnForge.git
cd LawnForge

# 获取最新主干
git checkout main
git pull --ff-only

# 创建功能分支
git checkout -b feat/<topic>
```

构建、运行与测试命令将在技术栈确定后于本节补充。

## 文档

- [文档索引与约定](docs/README.md)

## 许可证

尚未指定，待项目负责人确认后补充。
