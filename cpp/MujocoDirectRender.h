#ifndef MUJOCODIRECTRENDER_H
#define MUJOCODIRECTRENDER_H

#include <QQuickItem>
#include <QQuickWindow>
#include <QMutex>
#include <mujoco/mujoco.h>
#include <vector>

/**
 * @file MujocoDirectRender.h
 * @brief MuJoCo 仿真器的 Qt Quick 直接渲染组件头文件
 * @details 该组件实现了 MuJoCo 仿真环境在 Qt Quick 场景中的 OpenGL 直接渲染，
 *          提供了仿真控制、关节/执行器参数调节、鼠标交互视角控制等核心功能
 */

/**
 * @class MujocoDirectRender
 * @brief 继承自 QQuickItem 的 MuJoCo 渲染组件
 * @details 核心功能：
 *          1. 加载 MuJoCo XML 模型文件并初始化仿真环境
 *          2. OpenGL 直接渲染 MuJoCo 场景到 Qt Quick 界面
 *          3. 仿真运行/暂停控制、重置功能
 *          4. 执行器(Actuator)控制和关节(Joint)位置调节
 *          5. 鼠标/滚轮交互控制相机视角
 *          6. 信号槽机制同步仿真数据到 UI 层
 */
class MujocoDirectRender : public QQuickItem
{
    Q_OBJECT
    // QML 可访问的运行状态属性（读写+通知）
    Q_PROPERTY(bool running READ isRunning WRITE setRunning NOTIFY runningChanged)
    // QML 可访问的 XML 模型路径属性（读写+通知）
    Q_PROPERTY(QString xmlPath READ xmlPath WRITE setXmlPath NOTIFY xmlPathChanged)

public:
    /**
     * @brief 构造函数
     * @details 初始化错误处理回调、鼠标按钮接受策略、窗口变化信号连接
     */
    MujocoDirectRender();

    /**
     * @brief 析构函数
     * @details 标记 MuJoCo 未初始化，释放资源
     */
    ~MujocoDirectRender();

    /**
     * @brief 获取仿真运行状态
     * @return 当前是否处于运行状态
     */
    bool isRunning() const { return m_running; }

    /**
     * @brief 设置仿真运行/暂停状态
     * @param r 目标状态：true=运行，false=暂停
     */
    void setRunning(bool r);

    /**
     * @brief 获取当前加载的 XML 模型路径
     * @return XML 文件的本地路径
     */
    QString xmlPath() const { return m_xmlPath; }

    /**
     * @brief 设置 XML 模型路径并触发模型重载
     * @param path XML 文件路径（支持 file:// 协议或本地路径）
     */
    void setXmlPath(const QString &path);

    // -------------------------- 对外控制接口（QML 可调用） --------------------------
    /**
     * @brief 设置指定索引的执行器控制值
     * @param index 执行器索引（从 0 开始）
     * @param value 目标控制值（会自动匹配执行器的控制范围）
     */
    Q_INVOKABLE void setActuatorControl(int index, double value);

    /**
     * @brief 设置指定 qpos 索引的关节位置
     * @param qposIndex qpos 数组索引（对应模型的自由度索引）
     * @param value 目标关节位置值（弧度/米，取决于关节类型）
     */
    Q_INVOKABLE void setJointPosition(int qposIndex, double value);

    /**
     * @brief 重置仿真到初始状态
     * @details 重置 mjData 数据、控制值缓冲区、关节位置缓冲区
     */
    Q_INVOKABLE void resetSimulation();

signals:
    /**
     * @brief 运行状态变化通知信号
     */
    void runningChanged();

    /**
     * @brief XML 路径变化通知信号
     */
    void xmlPathChanged();

    /**
     * @brief 执行器信息初始化完成信号
     * @param names 所有执行器的名称列表
     * @param ranges 所有执行器的控制范围（[min0, max0, min1, max1, ...]）
     */
    void initActuators(QStringList names, QList<double> ranges);

    /**
     * @brief 关节信息初始化完成信号
     * @param names 所有单自由度关节的名称列表
     * @param ranges 所有关节的位置范围（[min0, max0, min1, max1, ...]）
     * @param qposIndices 每个关节对应的 qpos 数组索引列表
     */
    void initJoints(QStringList names, QList<double> ranges, QList<int> qposIndices);

    /**
     * @brief 仿真数据更新信号（每帧触发）
     * @param ctrls 当前所有执行器的控制值列表
     * @param qpos 当前所有自由度的位置值列表
     */
    void updateData(QList<double> ctrls, QList<double> qpos);

public slots:
    /**
     * @brief 核心渲染槽函数（绑定到 QQuickWindow::afterRendering 信号）
     * @details 包含 OpenGL 渲染设置、MuJoCo 仿真步进、场景渲染、数据同步等逻辑
     */
    void render();

    /**
     * @brief 窗口变化处理槽函数
     * @param win 新的 QQuickWindow 指针
     * @details 绑定窗口的 afterRendering 信号，设置渲染前不清空缓冲区
     */
    void handleWindowChanged(QQuickWindow *win);

    /**
     * @brief 触发模型重载
     * @details 标记需要重载模型，在下一帧渲染时执行关闭+重新初始化逻辑
     */
    void reloadModel();

protected:
    /**
     * @brief 鼠标按下事件重写
     * @param event 鼠标事件对象
     * @details 记录鼠标初始位置，标记鼠标按下状态
     */
    void mousePressEvent(QMouseEvent *event) override;

    /**
     * @brief 鼠标移动事件重写
     * @param event 鼠标事件对象
     * @details 根据鼠标位移和按键类型控制相机旋转/平移
     */
    void mouseMoveEvent(QMouseEvent *event) override;

    /**
     * @brief 鼠标释放事件重写
     * @param event 鼠标事件对象
     * @details 标记鼠标释放状态
     */
    void mouseReleaseEvent(QMouseEvent *event) override;

    /**
     * @brief 滚轮事件重写
     * @param event 滚轮事件对象
     * @details 根据滚轮位移控制相机缩放
     */
    void wheelEvent(QWheelEvent *event) override;

private:
    /**
     * @brief 初始化 MuJoCo 环境
     * @details 加载 XML 模型、创建仿真数据、初始化相机/场景/上下文、提取模型信息
     */
    void initMujoco();

    /**
     * @brief 关闭 MuJoCo 环境并释放资源
     * @details 释放上下文、场景、仿真数据、模型等资源，重置初始化状态
     */
    void closeMujoco();

    /**
     * @brief 提取模型的执行器和关节信息
     * @details 解析模型中的执行器列表、关节列表（过滤多自由度关节），
     *          初始化控制缓冲区和关节位置缓冲区，发送初始化信号到 UI
     */
    void extractModelInfo();

    // -------------------------- 成员变量 --------------------------
    bool m_running = false;              ///< 仿真运行状态：true=运行，false=暂停
    bool m_mujocoInitialized = false;    ///< MuJoCo 环境初始化状态标记
    bool m_needReload = false;           ///< 模型需要重载标记
    bool m_shouldReset = false;          ///< 仿真需要重置标记
    QString m_xmlPath;                   ///< 当前加载的 XML 模型本地路径

    QMutex m_renderMutex;                ///< 渲染互斥锁：保护多线程访问的 MuJoCo 数据

    // 数据双缓冲：用于 UI 与仿真线程的数据同步，避免直接操作 mjData
    std::vector<double> m_ctrlBuffer;    ///< 执行器控制值缓冲区（对应 d->ctrl）
    std::vector<double> m_qposBuffer;    ///< 关节位置值缓冲区（对应 d->qpos）

    // 鼠标交互相关
    QPointF m_lastMousePos;              ///< 上一帧鼠标位置
    bool m_isMousePressed = false;       ///< 鼠标是否按下标记

    // MuJoCo 核心对象
    mjModel* m = nullptr;                ///< MuJoCo 模型对象（存储仿真模型结构）
    mjData* d = nullptr;                 ///< MuJoCo 数据对象（存储仿真运行时数据）
    mjvCamera cam;                       ///< 渲染相机（控制视角）
    mjvOption opt;                       ///< 渲染选项（控制渲染样式）
    mjvScene scn;                        ///< 渲染场景（存储几何/灯光等）
    mjrContext con;                      ///< 渲染上下文（关联 OpenGL）
};

#endif // MUJOCODIRECTRENDER_H
