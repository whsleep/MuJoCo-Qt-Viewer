#include "MujocoDirectRender.h"
#include <QUrl>
#include <QDebug>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLExtraFunctions>

/**
 * @file MujocoDirectRender.cpp
 * @brief MuJoCo 仿真器的 Qt Quick 直接渲染组件实现文件
 * @details 实现了头文件中声明的所有方法，包含渲染逻辑、仿真控制、交互处理等核心功能
 */

/**
 * @brief 全局 MuJoCo 错误处理回调函数
 * @param msg 错误信息字符串
 * @details 将 MuJoCo 内部错误信息通过 Qt 日志系统输出
 */
static void my_mujoco_error_handler(const char* msg) {
    qCritical() << "[MuJoCo ERROR]" << msg;
}

/**
 * @brief 构造函数实现
 */
MujocoDirectRender::MujocoDirectRender() {
    // 设置 MuJoCo 全局错误处理回调
    mju_user_error = my_mujoco_error_handler;
    // 接受所有鼠标按钮事件
    setAcceptedMouseButtons(Qt::AllButtons);
    // 绑定窗口变化信号到处理函数
    connect(this, &QQuickItem::windowChanged, this, &MujocoDirectRender::handleWindowChanged);
}

/**
 * @brief 析构函数实现
 */
MujocoDirectRender::~MujocoDirectRender() {
    // 标记 MuJoCo 未初始化，避免析构时的资源访问冲突
    m_mujocoInitialized = false;
}

// ---------------------------------------------------------
// 运行/暂停切换
// ---------------------------------------------------------
/**
 * @brief 设置仿真运行/暂停状态
 * @param r 目标状态：true=运行，false=暂停
 * @details 状态切换时同步 qposBuffer 与当前仿真状态，确保暂停时 UI 滑块位置准确
 */
void MujocoDirectRender::setRunning(bool r) {
    // 状态未变化则直接返回
    if (m_running == r) return;

    // 加锁保护 MuJoCo 数据访问
    QMutexLocker locker(&m_renderMutex);

    // 同步 qposBuffer 与当前 d->qpos，保证暂停时 UI 显示的关节位置是最新的
    if (m && d) {
        for(int i=0; i<m->nq; ++i) {
            m_qposBuffer[i] = d->qpos[i];
        }
    }

    // 更新运行状态并发送信号
    m_running = r;
    emit runningChanged();

    // 触发窗口重绘
    if (window()) window()->update();
}

/**
 * @brief 设置 XML 模型路径并触发重载
 * @param path XML 文件路径（支持 file:// 协议或本地路径）
 */
void MujocoDirectRender::setXmlPath(const QString &path) {
    // 处理 file:// 协议路径转换为本地路径
    QString localPath = path;
    if (path.startsWith("file:")) {
        localPath = QUrl(path).toLocalFile();
    }

    // 路径未变化则直接返回
    if (m_xmlPath == localPath) return;

    // 更新路径并触发重载
    m_xmlPath = localPath;
    emit xmlPathChanged();
    reloadModel();
}

/**
 * @brief 窗口变化处理函数
 * @param win 新的 QQuickWindow 指针
 * @details 绑定窗口的 afterRendering 信号到渲染函数，设置渲染前不清空缓冲区
 */
void MujocoDirectRender::handleWindowChanged(QQuickWindow *win) {
    if (win) {
        // 绑定渲染信号（DirectConnection 确保在渲染线程执行）
        connect(win, &QQuickWindow::afterRendering,
                this, &MujocoDirectRender::render,
                Qt::DirectConnection);
        // 禁用 Qt 自动清空缓冲区，由 MuJoCo 自行处理
        win->setClearBeforeRendering(false);
    }
}

/**
 * @brief 重置仿真到初始状态
 * @details 标记重置标记，在下一帧渲染时执行重置逻辑
 */
void MujocoDirectRender::resetSimulation() {
    QMutexLocker locker(&m_renderMutex);
    m_shouldReset = true;
    if (window()) window()->update();
}

// ---------------------------------------------------------
// 独立的控制 Setters
// ---------------------------------------------------------
/**
 * @brief 设置指定索引的执行器控制值
 * @param index 执行器索引
 * @param value 目标控制值
 * @details 加锁保护缓冲区，确保线程安全
 */
void MujocoDirectRender::setActuatorControl(int index, double value) {
    QMutexLocker locker(&m_renderMutex);
    // 索引合法性检查
    if (index >= 0 && index < (int)m_ctrlBuffer.size()) {
        m_ctrlBuffer[index] = value;
    }
}

/**
 * @brief 设置指定 qpos 索引的关节位置
 * @param qposIndex qpos 数组索引
 * @param value 目标位置值
 * @details 加锁保护缓冲区，确保线程安全
 */
void MujocoDirectRender::setJointPosition(int qposIndex, double value) {
    QMutexLocker locker(&m_renderMutex);
    // 索引合法性检查
    if (qposIndex >= 0 && qposIndex < (int)m_qposBuffer.size()) {
        m_qposBuffer[qposIndex] = value;
    }
}

// ---------------------------------------------------------
// 提取模型信息 (分别提取 Actuator 和 Joint)
// ---------------------------------------------------------
/**
 * @brief 提取模型的执行器和关节信息
 * @details 解析模型元数据，初始化缓冲区，发送初始化信号到 UI 层
 */
void MujocoDirectRender::extractModelInfo() {
    // 模型未加载则直接返回
    if (!m) return;

    // 1. 提取执行器信息
    QStringList actNames;          // 执行器名称列表
    QList<double> actRanges;       // 执行器控制范围（min/max 成对存储）
    m_ctrlBuffer.assign(m->nu, 0.0); // 初始化控制缓冲区为 0

    for (int i = 0; i < m->nu; ++i) {
        // 获取执行器名称（无名称则使用默认命名）
        const char* name = mj_id2name(m, mjOBJ_ACTUATOR, i);
        actNames.append(name ? QString(name) : QString("Actuator %1").arg(i));

        // 获取执行器控制范围（无范围则默认 -1~1）
        double min = m->actuator_ctrlrange[2*i];
        double max = m->actuator_ctrlrange[2*i+1];
        if (min == 0 && max == 0) {
            min = -1.0;
            max = 1.0;
        }
        actRanges.append(min);
        actRanges.append(max);
    }

    // 2. 提取关节信息（过滤多自由度关节，简化 UI）
    QStringList jntNames;          // 关节名称列表
    QList<double> jntRanges;       // 关节位置范围（min/max 成对存储）
    QList<int> jntQposIndices;     // 关节对应的 qpos 索引列表

    // 初始化关节位置缓冲区
    m_qposBuffer.assign(m->nq, 0.0);
    // 同步当前仿真状态到缓冲区
    if(d) {
        for(int i=0; i<m->nq; ++i) {
            m_qposBuffer[i] = d->qpos[i];
        }
    }

    for (int j = 0; j < m->njnt; ++j) {
        int jtype = m->jnt_type[j];
        // 仅提取单自由度关节（旋转铰链/平移滑块）
        if (jtype == mjJNT_HINGE || jtype == mjJNT_SLIDE) {
            // 获取关节名称（无名称则使用默认命名）
            const char* name = mj_id2name(m, mjOBJ_JOINT, j);
            jntNames.append(name ? QString(name) : QString("Joint %1").arg(j));

            // 获取关节位置范围（无限制则默认 -π~π）
            double min = -3.14, max = 3.14;
            if (m->jnt_limited[j]) {
                min = m->jnt_range[2*j];
                max = m->jnt_range[2*j+1];
            }
            jntRanges.append(min);
            jntRanges.append(max);

            // 记录关节对应的 qpos 索引（关键：用于 UI 与仿真数据映射）
            jntQposIndices.append(m->jnt_qposadr[j]);
        }
    }

    // 异步发送初始化信号（QueuedConnection 确保在主线程执行）
    QMetaObject::invokeMethod(this, [=](){
            emit initActuators(actNames, actRanges);
            emit initJoints(jntNames, jntRanges, jntQposIndices);
        }, Qt::QueuedConnection);
}

// ---------------------------------------------------------
// 渲染循环
// ---------------------------------------------------------
/**
 * @brief 核心渲染函数
 * @details 每帧执行：OpenGL 环境设置、模型重载、仿真步进、场景渲染、数据同步
 */
void MujocoDirectRender::render() {
    // 窗口无效则直接返回
    if (!window()) return;

    // -------------------------- OpenGL 基础设置 --------------------------
    // 获取设备像素比（适配高分屏）
    qreal ratio = window()->devicePixelRatio();
    // 计算渲染区域尺寸（像素）
    int itemW = static_cast<int>(this->width() * ratio);
    int itemH = static_cast<int>(this->height() * ratio);
    // 计算渲染区域在窗口中的位置（Qt 坐标系转 OpenGL 坐标系）
    QPointF itemPos = this->mapToScene(QPointF(0, 0));
    int glY = static_cast<int>(window()->height() * ratio) - (static_cast<int>(itemPos.y() * ratio) + itemH);
    int glX = static_cast<int>(itemPos.x() * ratio);

    // 获取 OpenGL 扩展函数
    QOpenGLExtraFunctions *f = QOpenGLContext::currentContext()->extraFunctions();
    // 启用裁剪测试（仅渲染组件区域）
    f->glEnable(GL_SCISSOR_TEST);
    f->glScissor(glX, glY, itemW, itemH);
    // 启用深度测试（正确渲染 3D 层次）
    f->glEnable(GL_DEPTH_TEST);
    // 设置背景色（深灰色）
    f->glClearColor(0.2f, 0.2f, 0.2f, 1.0f);
    // 清空颜色和深度缓冲区
    f->glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // -------------------------- 模型重载与初始化 --------------------------
    bool reloadNow = false;
    {
        QMutexLocker locker(&m_renderMutex);
        if (m_needReload) {
            reloadNow = true;
            m_needReload = false;
        }
    }
    // 需要重载则先关闭当前 MuJoCo 环境
    if (reloadNow) closeMujoco();
    // 未初始化则执行初始化
    if (!m_mujocoInitialized) initMujoco();

    // -------------------------- 仿真逻辑与渲染 --------------------------
    if (m_mujocoInitialized && m && d) {
        // 重置 OpenGL 状态（避免 Qt 与 MuJoCo 的 OpenGL 状态冲突）
        f->glUseProgram(0);
        f->glBindVertexArray(0);
        f->glBindBuffer(GL_ARRAY_BUFFER, 0);
        f->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

        QMutexLocker locker(&m_renderMutex);

        // 执行仿真重置逻辑
        if (m_shouldReset) {
            mj_resetData(m, d);                          // 重置仿真数据
            std::fill(m_ctrlBuffer.begin(), m_ctrlBuffer.end(), 0.0); // 清空控制缓冲区
            // 同步重置后的 qpos 到缓冲区
            for(int i=0; i<m->nq; ++i) {
                m_qposBuffer[i] = d->qpos[i];
            }
            mj_forward(m, d);                            // 前向计算更新几何
            m_shouldReset = false;
        }

        // 1. 应用执行器控制值（无论运行/暂停都生效，支持暂停时预设）
        for (int i = 0; i < m->nu; ++i) {
            if (i < (int)m_ctrlBuffer.size()) {
                d->ctrl[i] = m_ctrlBuffer[i];
            }
        }

        if (m_running) {
            // [运行模式] 执行仿真步进（物理引擎主导）
            mj_step(m, d);

            // 同步最新 qpos 到缓冲区（供 UI 显示）
            for(int i=0; i<m->nq; ++i) {
                m_qposBuffer[i] = d->qpos[i];
            }
        }
        else {
            // [暂停模式] 应用 UI 设置的关节位置（用户主导）
            for (int i = 0; i < m->nq; ++i) {
                if (i < (int)m_qposBuffer.size()) {
                    d->qpos[i] = m_qposBuffer[i];
                }
            }
            mj_forward(m, d); // 仅前向计算更新几何，不执行物理步进
        }

        // 2. 渲染 MuJoCo 场景
        mjrRect viewport = {glX, glY, itemW, itemH};    // 渲染视口
        mjv_updateScene(m, d, &opt, NULL, &cam, mjCAT_ALL, &scn); // 更新场景
        mjr_render(viewport, &scn, &con);               // 执行渲染

        // 3. 发送数据更新信号到 UI
        {
            QList<double> ctrls;    // 当前控制值列表
            QList<double> qposVals; // 当前关节位置列表
            for(int i=0; i<m->nu; ++i) {
                ctrls.append(d->ctrl[i]);
            }
            for(int i=0; i<m->nq; ++i) {
                qposVals.append(d->qpos[i]);
            }
            locker.unlock(); // 解锁后发送信号（避免阻塞）
            emit updateData(ctrls, qposVals);
        }
    }

    // -------------------------- 清理 OpenGL 状态 --------------------------
    f->glDisable(GL_SCISSOR_TEST);
    if (window()) {
        window()->resetOpenGLState();
        // 运行状态或模型已初始化时，持续触发重绘
        if (m_running || (m_mujocoInitialized && m)) {
            window()->update();
        }
    }
}

/**
 * @brief 初始化 MuJoCo 环境
 * @details 加载 XML 模型、创建仿真数据、初始化渲染上下文、提取模型信息
 */
void MujocoDirectRender::initMujoco() {
    // 已初始化或路径无效则直接返回
    if (m_mujocoInitialized) return;
    if (m_xmlPath.isEmpty() || !QFile::exists(m_xmlPath)) return;

    // 转换路径为 C 字符串
    QByteArray pathBytes = m_xmlPath.toUtf8();
    char error[1000] = "";

    QMutexLocker locker(&m_renderMutex);
    // 加载 XML 模型
    m = mj_loadXML(pathBytes.constData(), 0, error, 1000);
    if (!m) {
        qCritical() << "XML Error:" << error;
        return;
    }

    // 创建仿真数据对象
    d = mj_makeData(m);

    // 初始化 MuJoCo 渲染组件
    mjv_defaultCamera(&cam);    // 默认相机设置
    mjv_defaultOption(&opt);    // 默认渲染选项
    mjv_defaultScene(&scn);     // 默认场景
    mjr_defaultContext(&con);   // 默认渲染上下文

    // 初始化场景和上下文（设置场景几何容量为 2000）
    mjv_makeScene(m, &scn, 2000);
    mjr_makeContext(m, &con, mjFONTSCALE_150);

    // 设置默认相机参数（自由视角，距离 3 米，看向 z=1 位置）
    cam.type = mjCAMERA_FREE;
    cam.distance = 3.0;
    cam.lookat[2] = 1.0;

    // 提取模型信息并发送到 UI
    extractModelInfo();

    // 标记初始化完成
    m_mujocoInitialized = true;
}

/**
 * @brief 关闭 MuJoCo 环境并释放资源
 */
void MujocoDirectRender::closeMujoco() {
    QMutexLocker locker(&m_renderMutex);
    if (m_mujocoInitialized) {
        // 释放 MuJoCo 资源
        mjr_freeContext(&con);
        mjv_freeScene(&scn);
        if (d) mj_deleteData(d);
        if (m) mj_deleteModel(m);

        // 重置状态和指针
        m_mujocoInitialized = false;
        m = nullptr;
        d = nullptr;
    }
}

/**
 * @brief 触发模型重载
 * @details 标记重载标记，在下一帧渲染时执行关闭+重新初始化
 */
void MujocoDirectRender::reloadModel() {
    QMutexLocker locker(&m_renderMutex);
    m_needReload = true;
    if (window()) window()->update();
}

/**
 * @brief 鼠标按下事件处理
 * @param event 鼠标事件对象
 */
void MujocoDirectRender::mousePressEvent(QMouseEvent *event) {
    m_lastMousePos = event->localPos();
    m_isMousePressed = true;
    event->accept();
}

/**
 * @brief 鼠标释放事件处理
 * @param event 鼠标事件对象
 */
void MujocoDirectRender::mouseReleaseEvent(QMouseEvent *event) {
    m_isMousePressed = false;
    event->accept();
}

/**
 * @brief 鼠标移动事件处理
 * @param event 鼠标事件对象
 * @details 根据鼠标按键类型控制相机旋转/平移
 */
void MujocoDirectRender::mouseMoveEvent(QMouseEvent *event) {
    if (!m_isMousePressed || !m_mujocoInitialized) return;

    QMutexLocker locker(&m_renderMutex);
    QPointF cur = event->localPos();
    // 计算鼠标位移
    double dx = cur.x() - m_lastMousePos.x();
    double dy = cur.y() - m_lastMousePos.y();

    // 根据按键类型确定相机操作
    int action = mjMOUSE_NONE;
    if (event->buttons() & Qt::LeftButton) {
        action = mjMOUSE_ROTATE_V; // 左键：旋转相机
    }
    else if (event->buttons() & Qt::RightButton) {
        action = mjMOUSE_MOVE_V;   // 右键：平移相机
    }

    // 执行相机移动
    if (action != mjMOUSE_NONE) {
        double h = height() > 0 ? height() : 1.0; // 避免除零
        mjv_moveCamera(m, action, dx/h, dy/h, &scn, &cam);
    }

    // 更新上一帧鼠标位置
    m_lastMousePos = cur;
    event->accept();
    update();
}

/**
 * @brief 滚轮事件处理
 * @param event 滚轮事件对象
 * @details 控制相机缩放
 */
void MujocoDirectRender::wheelEvent(QWheelEvent *event) {
    if (!m_mujocoInitialized) return;

    QMutexLocker locker(&m_renderMutex);
    // 计算滚轮滚动值（适配角度/像素两种滚轮模式）
    double scroll = event->angleDelta().y() / 120.0;
    if (scroll == 0) {
        scroll = event->pixelDelta().y();
    }

    // 执行相机缩放（负号反转方向：上滚放大，下滚缩小）
    mjv_moveCamera(m, mjMOUSE_ZOOM, 0.0, -0.05 * scroll, &scn, &cam);

    event->accept();
    update();
}
