#include <windows.h>
#include <appmodel.h>
#include <roapi.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>
#include "packaged_startup.h"
#include <QApplication>
#include <QCheckBox>
#include <QDesktopServices>
#include <QPointer>
#include <QUrl>
#include <optional>

namespace hexagon {
using namespace winrt::Windows::ApplicationModel;

// Qt's Windows GUI thread is STA. Balance this additional WinRT initialization
// on the same thread; C++/WinRT resumes these WinRT awaits in the caller's apartment.
struct WinRtApartment {
    const HRESULT status = RoInitialize(RO_INIT_SINGLETHREADED);
    ~WinRtApartment() {
        if (SUCCEEDED(status))
            RoUninitialize();
    }
};

bool hasPackageIdentity() {
    wchar_t family[PACKAGE_FAMILY_NAME_MAX_LENGTH + 1]{};
    UINT32 length = PACKAGE_FAMILY_NAME_MAX_LENGTH + 1;
    return GetCurrentPackageFamilyName(&length, family) == ERROR_SUCCESS &&
           wcscmp(family, L"2CD9E933.HexagonProxy_z52p93xgsndjp") == 0;
}

bool wasActivatedAtLogin() {
    if (!hasPackageIdentity())
        return false;
    WinRtApartment apartment;
    try {
        const auto args = AppInstance::GetActivatedEventArgs();
        return args && args.Kind() == Activation::ActivationKind::StartupTask;
    } catch (const winrt::hresult_error &) {
        return false;
    }
}

class StartupControl final : public QObject {
  public:
    StartupControl(QCheckBox *box, std::function<void(const QString &)> notify)
        : QObject(box), box(box), notify(std::move(notify)) {
        connect(box, &QCheckBox::clicked, this, [this](bool on) { update(this, on); });
        connect(qApp, &QApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state == Qt::ApplicationActive)
                update(this, std::nullopt);
        });
        update(this, std::nullopt);
    }

  private:
    QCheckBox *box;
    std::function<void(const QString &)> notify;
    bool busy = false;

    static winrt::fire_and_forget update(QPointer<StartupControl> self, std::optional<bool> requested) {
        if (self->busy)
            co_return;
        self->busy = true;
        self->box->setEnabled(false);
        WinRtApartment apartment;
        try {
            const auto task = co_await StartupTask::GetAsync(L"HexagonProxyStartup");
            if (!self)
                co_return;
            auto state = task.State();
            if (requested == true && state == StartupTaskState::Disabled)
                state = co_await task.RequestEnableAsync();
            else if (requested == false && state == StartupTaskState::Enabled) {
                task.Disable();
                state = task.State();
            }
            if (!self)
                co_return;
            const bool forced = state == StartupTaskState::DisabledByPolicy ||
                                state == StartupTaskState::EnabledByPolicy;
            self->box->setTristate(false);
            self->box->setChecked(state == StartupTaskState::Enabled ||
                                  state == StartupTaskState::EnabledByPolicy);
            self->box->setToolTip(forced ? QStringLiteral("此设置由 Windows 策略管理。") : QString());
            self->box->setEnabled(!forced);
            self->busy = false;
            if (requested == true && state == StartupTaskState::DisabledByUser) {
                self->notify(QStringLiteral("请在 Windows 启动应用设置中启用 HexagonProxy。"));
                QDesktopServices::openUrl(QUrl(QStringLiteral("ms-settings:startupapps")));
            }
        } catch (const winrt::hresult_error &e) {
            if (!self)
                co_return;
            const auto reason = QStringLiteral("无法读取或修改 Windows 启动任务：") +
                                QString::fromWCharArray(e.message().c_str());
            self->busy = false;
            self->box->setToolTip(reason);
            self->box->setCheckState(Qt::PartiallyChecked);
            self->box->setEnabled(false);
            if (requested)
                self->notify(reason);
        }
    }
};

void bindPackagedStartup(QCheckBox *box, std::function<void(const QString &)> notify) {
    new StartupControl(box, std::move(notify));
}
}
