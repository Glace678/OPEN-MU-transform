# 潮汐远征：默认单机全域数值覆盖与复核入口

> 本页保留上一版的历史记录；本轮数值、同步和运行验证以 [单机潮汐 v2 验收报告](SoloTidesReworkV2.md) 为准。

后续独立复核已有七职业、两种额外流派从一级逐只打怪到最终首通，及不同人数/关服场景的对照。最新证据与未验证边界见[独立玩家路线与对抗验证](SoloTidesIndependentReview.md)。

## 权威路径与覆盖分母

| 玩法 | 默认数值的实际读写位置 | 核对范围 |
| --- | --- | --- |
| 新建、成长与七职业基础/进阶 | Season 6 初始化、SoloTidesEquipmentAndSkillBudget、PlayerExperience、CreateCharacterAction、ItemAwareAttributeSystem | 7 个可建角色、18 形态；72 条人物成长关联，前 49 级每次 4 点，50 级起 5 点；已有等级、原累计经验和已分配属性保留。 |
| 伤害、防御、敌人命中、可选 PvP | MonsterAttributeHolder、AttackableExtensions、SoloTidesStarterBudget / WorldBudget / EventBudget / FinaleBudget | 5,652 个有效战斗绑定：开荒 25、开放世界 3,845、终章 11、实际活动 1,771；这份目录无遗漏项。一次加载后 73 张地图，不等于每张亲手通关。原有安全区、阵营、选择对手、格挡、未命中和盾分流继续工作；有效 PvP 命中按目标最大生命/盾用软上限压缩。 |
| 活动与脚本 | MapInitializer、ChaosCastleContext、BaseInvasionPlugIn、SoloTidesContentBudget | 原来已进实例的 1,078 波次/活动绑点与混沌城堡 693 手工刷点用实际事件怪的战斗预算，其中 112 个高位重型项；22 个活动表中的 7 入场费和 51 奖励改变。规则不挪活动坐标、秒表、王座、陷阱、坍塌、目标 ID 和判胜。自行配置的显式生命上限交给脚本，不用一般战斗公式覆盖。 |
| 开荒、经验、耐玩与首通 | SoloTidesStarterExperience、PlayerExperience、Party、SoloTidesFinale、SoloTidesPaceModelTests | 养成用实际累计表、地图、真实攻击抽样；七角色真实首杀与从 Lv.240 后段夹具的原门首领通关，两者与完整中档时长模型分开。职业折扣或旧路径允许其他停点，最终仍须击败 Selupan。 |
| 大师、阵亡、重置 | SoloTidesContentEconomy、SoloTidesStarterExperience、死亡两个插件、原重置配置 | 大师有独立受限奖励，50 个已识别正向大师效果降低，不动大师等级/技能槽兼容；普通 PvE 死亡 Lv.12 前不扣经验和 Zen，之后装备/职业仍有差别，Zen 只扣身上有限额度、不扣仓库；原有 PvP 敌对标记处置不走这一保护。默认重置关闭，管理员的另外定制重置不属于主线，原设置也不被隐改。 |
| 装备与技能体系 | 初始 Item/Skills 配置、SoloTidesEquipmentAndSkillBudget、ItemPowerUp 及原学习/释放路径 | 677 项物品、105 类词条、1,466 基础加成、435 套装组、25 强化表；实际压缩 479 基础加成、395 真正的穿戴/学习门槛、66 强化项。284 个技能验证 ID，128 伤害、10 冷却、170 法力、87 AP 改变。保留低端、项目可用技能和动作语义，不为了数字变化修改兼容 ID、碰撞框或施法动作帧。 |
| 钱包、强化、掉落和补给 | AttackableNpcBase、ItemPriceCalculator、NPC 买卖维修/合成交易、DefaultDropGenerator、SoloTidesRecovery | 开放世界 Zen 独立于经验；22 商店可走已有普通金币，用精确价格/维修曲线；核对 39 工艺、10 珠宝组合、108 配置掉落组，34 概率权重实际变更。合规单机合成保留已有不失败规则；保证掉落和技术槽位不替换。药水/苹果共用原子冷却与封顶恢复。对全部高阶组合的经济套利尚应独立审计，不能通过改数字总量自证。 |
| 任务、地区、传送 | QuestCompletionAction、SoloTidesContentBudget、WarpAction、SoloTidesTravelQuotePacket、TravelQuoteCache | 加载 499 任务与 39 传送。16 任务费、565 击杀目标、8 物品目标实际改变，空重复任务不能刷钱；7 项传送费、20 步行门得到新预算。M 菜单显示权威等级/费用，Lv.239 拒收、Lv.240 正常扣 14 Zen。原有动作、地图资源、任务键留存。 |
| 各类伙伴 | PlayerSummon、PetExperiencePlugIn、AttackableExtensions | 用当前等级的召唤生命上限与有效伤害预算；训练经验单次上限。延续原累计表、已训等级、专长及各宠物客制行为。各宠物都可继续按原规则取得，没有额外收费门槛。 |
| 由 1–500 人驱动 | GameContext 真进入世界的不同账号名册、SoloTidesPopulation、Party、AttackableNpcBase | 全输入、快照、分图、重复登录、首领不随人数改血与评分。局部繁忙有基础刷新补偿，中等规模更强，单人图仍正常，XP/Zen 只分一笔。测试本机多连接是额外证据，图形活跃战斗不能由公式边界推出。 |
| 取消氪金 | SoloCashShopCatalog、SoloCashShopService、服务端现金商店回包与普通 Zen 掉落/供应商 | 默认潮汐现金商店无可买目录、不可用旧积分购买数值。已领道具/旧账本不被删；普通补给与合法卷轴从游戏内商人取得，不开外部收费路线。 |

## 数据边界

本版重做默认 Season 6 本机/局域共享档的运行数值。老协议、其他明确选定玩法、第三方自定义显式数值不替换；不修改既有角色资产。重复启动检查一次性配置标记，避免多次压缩。对已安装旧单机配置是一次增量事务，想反向迁移应备份配置、按已有数据库工作流程恢复，不是删除玩家存档或省略启动标记就能撤销。把坐标、协议 ID、技术容量/持久化格式改成其他数字不属于游戏平衡。绑定目录的「未归类 0」不等价于逐个独立跑完 5,652 场战斗。

## 下一轮独立检查应挑战

1. 用非作者的玩法和属性分配复跑不同种子；特别测试辅助弓箭手、力量和法力魔剑士、晚期法师的正经可得补给、武器、技能组合。突击快慢假设并另跑整局，不能把表格当真人计时。
2. 在已有角色的隔离副本复查重复安装、属性基数、专用活动重刷、重复任务领取、宝石捆绑和高阶 NPC 交易，不误毁原有货币或装备。
3. 复核战斗位置退出、在最后一击切角色、组队资格在掉落延迟中变化、1→500→1 阵风与公共地图。本机顺序登录建角后同图保持 500 已通过；同一批连接集中退出时强行同时关服曾超过 45 秒，须独立复现并比较原版。实际高并发打怪、长时间数据库和客户端渲染资源仍需单独验收。
4. 用对应版本有完整合法资料的客户端实际查看地图菜单、多人同图范围与战斗手感。单元测试、命中抽样、真实协议无画面入图以及真人完整游戏要分别报告。

这轮 .NET 10.0.404 Release 的服务端 Startup 构建 0 错误，最终相关 .NET 筛选回归 128/128；独立 C++/UBSan 报价复核 15 项/267 断言包含真实服务端生成的传送字节。两套测试非全仓库四百万行审计。

    dotnet test OpenMU/tests/MUnique.OpenMU.Tests/MUnique.OpenMU.Tests.csproj -c Release -p:ci=true -p:NuGetLockFilePath=obj/solo-tides.validation.lock.json --filter 'FullyQualifiedName~SoloTides|FullyQualifiedName~SoloCashShopTests|FullyQualifiedName~BalanceV1EarlyEconomyTests|FullyQualifiedName~CraftingTransactionOrderTests|FullyQualifiedName~EarlyGameCombatWinnableTests|FullyQualifiedName~MoneyDistributionTest'

详细复现入口见 [单机时长](SoloTidesSoloRouteAndPace.md)、[传送及可选内容](SoloTidesCampaignContentAndTravel.md)、[实际接入](SoloTidesLoopbackAdmission.md)。
