#include "PathEditor.h"
#include "TimestampPreviewEditor.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCache>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QFutureWatcher>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPromise>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QScreen>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QThreadPool>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <Termaster/Core/Gui/Icons.h>
#include <Termaster/Core/Gui/Settings/SettingsFormModel.h>
#include <Termaster/Core/Gui/Settings/SettingsWidgetRegistry.h>
#include <Termaster/Core/Gui/Terminal/TerminalDisplay.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <stdexcept>

#if defined(Q_OS_WIN) && defined(Q_CC_MSVC)
#include <qt_windows.h>
// Windows types must be defined before the DirectWrite headers.
#include <dwrite_1.h>
#include <wrl/client.h>
#endif

namespace
{
class EditorAdapter final : public SettingsFieldEditor
{
public:
    EditorAdapter(std::unique_ptr<PluginHost::FieldEditor> editor, QWidget* parent) :
        SettingsFieldEditor(parent), _editor(std::move(editor))
    {
        if (!_editor || !_editor->widget())
        {
            throw std::invalid_argument("Plugin editor returned no widget");
        }
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(_editor->widget());
        const QPointer<EditorAdapter> self(this);
        _editor->setChangedCallback([self] {
            if (self)
            {
                emit self->valueChanged();
            }
        });
    }
    ~EditorAdapter() override
    {
        _editor->setChangedCallback({});
        _editor.reset();
    }
    QVariant value() const override
    {
        return _editor->value();
    }
    void setValue(const QVariant& value) override
    {
        _editor->setValue(value);
    }
    void setContext(const QVariantMap& context) override
    {
        _editor->setValue(context);
    }
    bool hasAcceptableInput() const override
    {
        return _editor->inputError().isEmpty();
    }
    QString inputError() const override
    {
        const auto error = _editor->inputError();
        return QString(error.constData(), error.size());
    }

private:
    std::unique_ptr<PluginHost::FieldEditor> _editor;
};

class TerminalPreviewEditor final : public SettingsFieldEditor
{
public:
    TerminalPreviewEditor(const SettingsSchema::Field& field, QWidget* parent) : SettingsFieldEditor(parent)
    {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto* box      = new QGroupBox(field.presentation.value("title", tr("Terminal preview")).toString(), this);
        auto* contents = new QVBoxLayout(box);
        _display       = new TerminalDisplay(box);
        _display->setObjectName("settingsAppearancePreview");
        _display->setAccessibleName(tr("Terminal appearance draft preview"));
        _display->setFocusPolicy(Qt::NoFocus);
        _display->setAttribute(Qt::WA_TransparentForMouseEvents);
        _display->viewport()->setAttribute(Qt::WA_TransparentForMouseEvents);
        _display->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        _display->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        _display->setFixedHeight(220);
        connect(_display, &TerminalDisplay::terminalSizeChanged, this, [this] {
            _sampleDirty = true;
            _scheduleSample();
        });
        contents->addWidget(_display);
        layout->addWidget(box);
    }
    QVariant value() const override
    {
        return {};
    }
    void setValue(const QVariant&) override
    {
    }
    void setContext(const QVariantMap& context) override
    {
        QVariantMap appearance {
            {"scrollbackLines", 1}
        };
        for (const auto& key :
             {QString("fontFamily"), QString("fontSize"), QString("foreground"), QString("background")})
        {
            appearance.insert(key, context.value("appearance/" + key));
        }
        if (appearance == _appearance)
        {
            return;
        }
        _sampleDirty = true;
        _appearance  = appearance;
        _display->setAppearance(appearance);
        const auto lineHeight = std::ceil(QFontMetricsF(_display->font(), _display->viewport()).height());
        _display->setFixedHeight(std::max(220, static_cast<int>(7 * lineHeight) + 2 * _display->frameWidth()));
        _scheduleSample();
    }

protected:
    void showEvent(QShowEvent* event) override
    {
        SettingsFieldEditor::showEvent(event);
        _scheduleSample();
    }

private:
    QVariantMap      _appearance;
    TerminalDisplay* _display       = nullptr;
    bool             _samplePending = false;
    bool             _sampleDirty   = true;

    void _scheduleSample()
    {
        if (!_sampleDirty || _samplePending || !isVisible())
        {
            return;
        }
        _samplePending = true;
        QTimer::singleShot(0, this, [this] {
            _samplePending = false;
            if (isVisible())
            {
                _sampleDirty = false;
                _renderSample();
            }
        });
    }
    void _renderSample()
    {
        // Recreate after geometry changes: resizing a previously wrapped screen cannot restore clipped text.
        QByteArray sample  = "\x1b[?7lABCDEFGHIJKLMNOPQRSTUVWXYZ\r\n"
                             "abcdefghijklmnopqrstuvwxyz 0123456789\r\n"
                             "!@#$%^&*() []{} <> /\\ | ~` +=:;,.?\r\n";
        sample            += QStringLiteral("Кириллица: Привет мир! ┌─┬─┐ │ └─┴─┘\r\n").toUtf8();
        sample            += "\x1b[1mBold\x1b[0m \x1b[3mItalic\x1b[0m \x1b[4mUnderline\x1b[0m "
                             "\x1b[9mStrike\x1b[0m \x1b[7mReverse\x1b[0m\r\nFG ";
        for (int index = 0; index < 16; ++index)
        {
            sample += "\x1b[" + QByteArray::number(index < 8 ? 30 + index : 90 + index - 8) + "m"
                    + QByteArray::number(index, 16).toUpper() + " ";
        }
        sample += "\x1b[0m\r\nBG ";
        for (int index = 0; index < 16; ++index)
        {
            sample += "\x1b[" + QByteArray::number(index < 8 ? 40 + index : 100 + index - 8) + "m  ";
        }
        sample += "\x1b[0m\x1b[?25l";
        _display->clear();
        _display->receive(sample);
    }
};
template <class Base>
class NumericSpinBox : public Base
{
public:
    explicit NumericSpinBox(QWidget* parent) : Base(parent)
    {
    }

    bool normalizing() const
    {
        return _normalizing;
    }

    void setSteppedCallback(std::function<void()> callback)
    {
        _stepped = std::move(callback);
    }
    void setActivatedCallback(std::function<void()> callback)
    {
        _activated = std::move(callback);
    }

protected:
    void stepBy(int steps) override
    {
        const QPointer<NumericSpinBox> guard(this);
        Base::stepBy(steps);
        if (!guard)
        {
            return;
        }
        const auto callback = _stepped;
        if (callback)
        {
            callback();
        }
    }
    bool event(QEvent* event) override
    {
        if (event->type() != QEvent::Show && event->type() != QEvent::Hide && event->type() != QEvent::FocusIn
            && event->type() != QEvent::FocusOut)
        {
            return Base::event(event);
        }
        // Qt normalizes an incomplete draft on hide and focus changes. Such text has no
        // corresponding numeric model value and must survive filtering and branch switches.
        const bool preserve = !this->lineEdit()->hasAcceptableInput();
        const auto text     = preserve ? this->lineEdit()->text() : QString {};
        const bool previous = _normalizing;
        _normalizing        = true;
        const QPointer<NumericSpinBox> guard(this);
        const bool                     result = Base::event(event);
        if (!guard)
        {
            return result;
        }
        if (preserve && this->lineEdit()->text() != text)
        {
            const QSignalBlocker blocker(this->lineEdit());
            this->lineEdit()->setText(text);
        }
        _normalizing        = previous;
        const auto callback = _activated;
        if ((event->type() == QEvent::Show || event->type() == QEvent::FocusIn) && callback)
        {
            callback();
        }
        return result;
    }

private:
    bool                  _normalizing = false;
    std::function<void()> _stepped;
    std::function<void()> _activated;
};
class NumberSpinBox final : public NumericSpinBox<QDoubleSpinBox>
{
public:
    explicit NumberSpinBox(QWidget* parent) : NumericSpinBox<QDoubleSpinBox>(parent)
    {
        setLocale(QLocale::c());
        setDecimals(323);
    }
    QSize sizeHint() const override
    {
        return QSize(fontMetrics().horizontalAdvance(QStringLiteral("-9007199254740991.123")) + 32,
                     QDoubleSpinBox::sizeHint().height());
    }

protected:
    QString textFromValue(double value) const override
    {
        return QString::number(value, 'g', 17);
    }
    double valueFromText(const QString& text) const override
    {
        bool         ok     = false;
        const double parsed = text.toDouble(&ok);
        return ok && std::isfinite(parsed) ? parsed : value();
    }
    QValidator::State validate(QString& text, int& position) const override
    {
        Q_UNUSED(position)
        bool         ok     = false;
        const double parsed = text.toDouble(&ok);
        if (ok && std::isfinite(parsed) && parsed >= minimum() && parsed <= maximum()
            && (decimals() != 0 || std::trunc(parsed) == parsed))
        {
            return QValidator::Acceptable;
        }
        const QRegularExpression partial(QStringLiteral("^[+-]?(?:[0-9]*(?:\\.[0-9]*)?)(?:[eE][+-]?[0-9]*)?$"));
        return partial.match(text).hasMatch() ? QValidator::Intermediate : QValidator::Invalid;
    }
};

// Qt can populate every style of each Windows family on the first pitch query.
// Read the shared DirectWrite metadata once, leaving unknown and mixed families to Qt.
#if defined(Q_OS_WIN) && defined(Q_CC_MSVC)
QHash<QString, bool> systemFontPitches()
{
    QHash<QString, bool> result;

    using Microsoft::WRL::ComPtr;
    ComPtr<IDWriteFactory>        factory;
    ComPtr<IDWriteFontCollection> collection;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
                                   __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(factory.GetAddressOf())))
        || FAILED(factory->GetSystemFontCollection(&collection)))
    {
        return result;
    }

    QSet<QString> mixed;
    auto          record = [&](IDWriteLocalizedStrings* names, bool fixed) {
        for (UINT32 i = 0; i < names->GetCount(); ++i)
        {
            wchar_t name[256];
            if (SUCCEEDED(names->GetString(i, name, std::size(name))))
            {
                const auto family = QString::fromWCharArray(name);
                if (result.value(family, fixed) != fixed)
                {
                    mixed.insert(family);
                }
                result.insert(family, fixed);
            }
        }
    };

    for (UINT32 i = 0; i < collection->GetFontFamilyCount(); ++i)
    {
        ComPtr<IDWriteFontFamily>       family;
        ComPtr<IDWriteLocalizedStrings> names;
        if (FAILED(collection->GetFontFamily(i, &family)) || FAILED(family->GetFamilyNames(&names)))
        {
            continue;
        }
        for (UINT32 j = 0; j < family->GetFontCount(); ++j)
        {
            ComPtr<IDWriteFont>  font;
            ComPtr<IDWriteFont1> face;
            if (FAILED(family->GetFont(j, &font)) || FAILED(font.As(&face)))
            {
                continue;
            }

            const bool fixed = face->IsMonospacedFont();
            record(names.Get(), fixed);
            // Qt also exposes legacy Win32 family names for some weights and widths.
            ComPtr<IDWriteLocalizedStrings> aliases;
            BOOL                            available = FALSE;
            if (SUCCEEDED(
                    font->GetInformationalStrings(DWRITE_INFORMATIONAL_STRING_WIN32_FAMILY_NAMES, &aliases, &available))
                && available)
            {
                record(aliases.Get(), fixed);
            }
        }
    }
    for (const auto& family : std::as_const(mixed))
    {
        result.remove(family);
    }
    return result;
}
#endif

/** Shared by font editors of one registry. Metrics belong to a single display context. */
struct FontCatalog
{
    QStringList                          names;
    QHash<QString, bool>                 pitches;
    qsizetype                            classified = 0;
    QCache<QString, QSize>               sizes {128};
    QFont                                font;
    QPointer<QStyle>                     style;
    int                                  dpi   = 0;
    qreal                                scale = 0;
    QFutureWatcher<QHash<QString, bool>> lookup;
    QThreadPool                          workers;

    bool preparePitches()
    {
#if defined(Q_OS_WIN) && defined(Q_CC_MSVC)
        if (classified == 0 && QGuiApplication::platformName() == "windows")
        {
            if (!lookup.future().isValid())
            {
                // A cold system inventory can block for tens of milliseconds. Only
                // DirectWrite runs here. The private pool drains on registry teardown.
                workers.setMaxThreadCount(1);
                workers.setExpiryTimeout(0);
                QPromise<QHash<QString, bool>> promise;
                promise.start();
                lookup.setFuture(promise.future());
                workers.start([promise = std::move(promise)]() mutable {
                    promise.addResult(systemFontPitches());
                    promise.finish();
                });
            }
            if (!lookup.future().isFinished())
            {
                return false;
            }
            pitches = lookup.result();
        }
#endif
        return true;
    }
};

class FamilyCombo final : public QComboBox
{
public:
    using QComboBox::QComboBox;
    std::function<void()> prepare;

    void showPopup() override
    {
        prepare();
        QComboBox::showPopup();
    }

protected:
    void keyPressEvent(QKeyEvent* event) override
    {
        prepare();
        QComboBox::keyPressEvent(event);
    }

    void wheelEvent(QWheelEvent* event) override
    {
        prepare();
        QComboBox::wheelEvent(event);
    }
};

class FontFamilyDelegate final : public QStyledItemDelegate
{
public:
    FontFamilyDelegate(QComboBox* combo, std::shared_ptr<FontCatalog> catalog) :
        QStyledItemDelegate(combo), _combo(combo), _catalog(std::move(catalog))
    {
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        const QString family = index.data(Qt::DisplayRole).toString();
        auto&         cache  = *_catalog;
        if (cache.font != option.font || cache.dpi != _combo->logicalDpiY()
            || cache.scale != _combo->devicePixelRatioF() || cache.style != _combo->style())
        {
            cache.sizes.clear();
            cache.font  = option.font;
            cache.dpi   = _combo->logicalDpiY();
            cache.scale = _combo->devicePixelRatioF();
            cache.style = _combo->style();
        }
        if (const auto* size = cache.sizes.object(family))
        {
            return *size;
        }
        // Qt can ask for every row while laying out the popup. Only load a
        // sample font for the current label. The delegate paints visible samples.
        if (index.row() != _combo->currentIndex())
        {
            const QFontMetrics metrics(option.font);
            return QSize(2 * metrics.horizontalAdvance(family) + 36, metrics.height() + 10);
        }
        QFont sample = option.font;
        sample.setFamily(family);
        const QFontMetrics normalMetrics(option.font);
        const QFontMetrics sampleMetrics(sample);
        const QSize        size(normalMetrics.horizontalAdvance(family) + sampleMetrics.horizontalAdvance(family) + 36,
                                std::max(normalMetrics.height(), sampleMetrics.height()) + 8);
        cache.sizes.insert(family, new QSize(size));
        return size;
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyleOptionViewItem background(option);
        initStyleOption(&background, index);
        const QString family = background.text;
        background.text.clear();
        const auto* style = option.widget ? option.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &background, painter, option.widget);

        painter->save();
        painter->setClipRect(option.rect);
        const bool   selected  = option.state & QStyle::State_Selected;
        const QColor textColor = option.palette.color(selected ? QPalette::HighlightedText : QPalette::Text);
        if (selected)
        {
            // Native inactive popup painting may otherwise combine a pale background with white text.
            painter->fillRect(option.rect, option.palette.color(QPalette::Highlight));
        }
        painter->setPen(textColor);
        painter->setFont(option.font);
        const QFontMetrics normalMetrics(option.font);
        const QRect        content     = option.rect.adjusted(6, 0, -6, 0);
        const int          normalWidth = normalMetrics.horizontalAdvance(family);
        painter->drawText(content,
                          Qt::AlignLeft | Qt::AlignVCenter,
                          normalMetrics.elidedText(family, Qt::ElideRight, content.width()));
        QFont sample = option.font;
        sample.setFamily(family);
        const int sampleLeft = content.left() + normalWidth + 24;
        // The closed combo retains a readable UI-font label when both names cannot fit.
        if (sampleLeft + QFontMetrics(sample).horizontalAdvance(family) <= content.right() + 1)
        {
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setBrush(painter->pen().color());
            painter->setPen(Qt::NoPen);
            painter->drawEllipse(QPointF(content.left() + normalWidth + 12, content.center().y()), 2, 2);
            painter->setPen(textColor);
            painter->setFont(sample);
            painter->drawText(QRect(sampleLeft, content.top(), content.right() - sampleLeft + 1, content.height()),
                              Qt::AlignLeft | Qt::AlignVCenter,
                              family);
        }
        painter->restore();
    }

private:
    QComboBox*                   _combo;
    std::shared_ptr<FontCatalog> _catalog;
};

class FontFamilyEditor final : public SettingsFieldEditor
{
public:
    FontFamilyEditor(QWidget* parent, std::shared_ptr<FontCatalog> catalog) :
        SettingsFieldEditor(parent), _catalog(std::move(catalog))
    {
        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        _combo          = new FamilyCombo(this);
        _combo->prepare = [this] {
            if (!_populated)
            {
                _populate();
            }
            _sizePopup();
        };
        auto* list = new QListView(_combo);
        list->setUniformItemSizes(true);
        _combo->setView(list);
        _combo->setObjectName("settingsFontFamily");
        _combo->setAccessibleName(tr("Font family"));
        _combo->setItemDelegate(new FontFamilyDelegate(_combo, _catalog));
        _combo->setLabelDrawingMode(QComboBox::LabelDrawingMode::UseDelegate);
        _combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        _combo->setMinimumContentsLength(26);
        _combo->setMaxVisibleItems(12);
        _combo->view()->setTextElideMode(Qt::ElideNone);
        layout->addWidget(_combo, 1);
        _filter = new QComboBox(this);
        _filter->setObjectName("settingsFontFilter");
        _filter->setAccessibleName(tr("Font type filter"));
        _filter->setToolTip(tr("Filter available font families without changing the selected value"));
        _filter->addItems({tr("All fonts"), tr("Monospaced"), tr("Proportional")});
        layout->addWidget(_filter);
        connect(_filter, &QComboBox::currentIndexChanged, this, [this] { _populate(); });
        connect(&_catalog->lookup, &QFutureWatcherBase::finished, this, [this] {
            if (_populated && !_combo->isEnabledTo(this))
            {
                _populate();
            }
        });
        connect(qApp, &QGuiApplication::fontDatabaseChanged, this, [this] {
            _populated = false;
            _combo->setEnabled(true);
            _refresh();
        });
        connect(_combo, &QComboBox::activated, this, [this](int index) {
            _value = _combo->itemText(index);
            emit valueChanged();
        });
    }

    QVariant value() const override
    {
        return _value;
    }
    void setValue(const QVariant& value) override
    {
        _value = value;
        _refresh();
    }

private:
    std::shared_ptr<FontCatalog> _catalog;
    FamilyCombo*                 _combo  = nullptr;
    QComboBox*                   _filter = nullptr;
    QVariant                     _value;
    bool                         _populated = false;

    void _refresh()
    {
        if (_populated)
        {
            _populate();
            return;
        }

        const QSignalBlocker blocker(_combo);
        _combo->clear();
        _combo->addItem(_value.toString());
        _combo->setToolTip(_value.toString());
    }

    void _populate()
    {
        const QSignalBlocker blocker(_combo);
        if (_catalog->names.isEmpty())
        {
            _catalog->names = QFontDatabase::families();
        }
        const int filter = _filter->currentIndex();
        _populated       = true;
        QStringList names;
        if (filter == 0)
        {
            names = _catalog->names;
        }
        else
        {
            // Keep the filter and the rest of the dialog usable during cold font engine loads.
            if (!_catalog->preparePitches())
            {
                _combo->setEnabled(false);
                _combo->setToolTip(tr("Checking installed fonts…"));
                return;
            }
            QElapsedTimer slice;
            slice.start();
            while (_catalog->classified < _catalog->names.size())
            {
                const auto& family = _catalog->names.at(_catalog->classified++);
                if (!_catalog->pitches.contains(family))
                {
                    _catalog->pitches.insert(family, QFontDatabase::isFixedPitch(family));
                }
                if (slice.elapsed() >= 4)
                {
                    _combo->setEnabled(false);
                    _combo->setToolTip(tr("Checking installed fonts…"));
                    QTimer::singleShot(0, this, [this] {
                        if (!_combo->isEnabledTo(this))
                        {
                            _populate();
                        }
                    });
                    return;
                }
            }
            for (const auto& family : std::as_const(_catalog->names))
            {
                if (_catalog->pitches.value(family) == (filter == 1))
                {
                    names.append(family);
                }
            }
        }
        _combo->setEnabled(true);
        _combo->clear();
        _combo->addItems(names);
        int selected = _combo->findText(_value.toString(), Qt::MatchExactly);
        if (selected < 0)
        {
            // Keep unavailable or filtered-out configured names visible without substituting a font.
            _combo->insertItem(0, _value.toString());
            _combo->setItemData(0,
                                _catalog->names.contains(_value.toString()) ?
                                    tr("Current family retained outside the selected filter") :
                                    tr("Configured family is unavailable on this computer"),
                                Qt::ToolTipRole);
            selected = 0;
        }
        _combo->setCurrentIndex(selected);
        _combo->setToolTip(_value.toString());
        _sizePopup();
    }

    void _sizePopup()
    {
        QStyleOptionViewItem option;
        option.initFrom(_combo);
        const auto selected = _combo->model()->index(_combo->currentIndex(), 0);
        const auto width    = std::max(_combo->itemDelegate()->sizeHint(option, selected).width() + 24,
                                       _combo->fontMetrics().horizontalAdvance(QString(52, 'M')));
        _combo->view()->setMinimumWidth(std::min(width, _combo->screen()->availableGeometry().width() - 32));
    }
};

/** Unsigned exact integer presentation; the settings value remains numeric. */
class HexIntegerEditor final : public SettingsFieldEditor
{
public:
    HexIntegerEditor(const SettingsSchema::Field& field, QWidget* parent) : SettingsFieldEditor(parent), _field(field)
    {
        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        _input = new QLineEdit(this);
        _input->setObjectName("settingsHexInteger");
        _input->setMaxLength(32);
        _input->setValidator(new QRegularExpressionValidator(QRegularExpression("(?:0[xX])?[0-9a-fA-F]+"), _input));
        layout->addWidget(_input);
        connect(_input, &QLineEdit::textChanged, this, [this] {
            _untouched = false;
            emit valueChanged();
        });
        connect(_input, &QLineEdit::editingFinished, this, [this] {
            if (!_untouched && hasAcceptableInput())
            {
                const QSignalBlocker blocker(_input);
                _input->setText(_formatted(value()));
            }
        });
    }

    QVariant value() const override
    {
        if (_untouched)
        {
            return _value;
        }
        bool       ok     = false;
        const auto parsed = _input->text().toULongLong(&ok, 16);
        return ok ? QVariant::fromValue(parsed) : QVariant(_input->text());
    }
    void setValue(const QVariant& value) override
    {
        _value     = value;
        _untouched = true;
        const QSignalBlocker blocker(_input);
        _input->setText(_formatted(value));
    }
    bool hasAcceptableInput() const override
    {
        return inputError().isEmpty();
    }
    QString inputError() const override
    {
        if (_untouched)
        {
            return {};
        }
        if (!_input->hasAcceptableInput() || value().typeId() == QMetaType::QString)
        {
            return tr("Enter a hexadecimal integer, optionally prefixed with 0x");
        }
        const double parsed  = value().toDouble();
        const double minimum = std::max(0.0, _field.definition.value("minimum", 0).toDouble());
        const double maximum = std::min(9007199254740991.0,
                                        _field.definition.value("maximum", 9007199254740991.0).toDouble());
        if (parsed < minimum || parsed > maximum
            || (_field.definition.contains("exclusiveMinimum")
                && parsed <= _field.definition.value("exclusiveMinimum").toDouble())
            || (_field.definition.contains("exclusiveMaximum")
                && parsed >= _field.definition.value("exclusiveMaximum").toDouble()))
        {
            return tr("Hexadecimal integer is outside the permitted range");
        }
        return {};
    }

private:
    SettingsSchema::Field _field;
    QLineEdit*            _input = nullptr;
    QVariant              _value;
    bool                  _untouched = true;

    QString _formatted(const QVariant& value) const
    {
        const auto   type    = value.typeId();
        const bool   numeric = type == QMetaType::Int || type == QMetaType::UInt || type == QMetaType::LongLong
                            || type == QMetaType::ULongLong || type == QMetaType::Double || type == QMetaType::Float;
        const double number  = numeric ? value.toDouble() : -1;
        if (numeric && std::isfinite(number) && number >= 0 && number <= 9007199254740991.0
            && std::trunc(number) == number)
        {
            return QStringLiteral("0x") + QString::number(value.toULongLong(), 16).toUpper();
        }
        return value.toString();
    }
};

class BuiltinEditor final : public SettingsFieldEditor
{
public:
    BuiltinEditor(const SettingsSchema::Field& field, QWidget* parent) : SettingsFieldEditor(parent), _field(field)
    {
        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        const auto hint = field.widget;
        if (hint == "enumCombo" || (hint.isEmpty() && field.definition.contains("enum")))
        {
            _combo = new QComboBox(this);
            for (const auto& item : field.definition.value("enum").toList())
            {
                const auto titles = field.presentation.value("variantTitles").toMap();
                _combo->addItem(titles.value(item.toString(), item.isValid() ? item.toString() : "null").toString(),
                                item);
            }
            layout->addWidget(_combo);
            connect(_combo, &QComboBox::currentIndexChanged, this, [this] { _changed(); });
        }
        else if (hint == "boolCheckBox" || (hint.isEmpty() && field.type == "boolean"))
        {
            _check = new QCheckBox(this);
            layout->addWidget(_check);
            setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
            connect(_check, &QCheckBox::toggled, this, [this] { _changed(); });
        }
        else if (hint == "multiline" || _yaml())
        {
            _text = new QPlainTextEdit(this);
            _text->setMinimumHeight(90);
            _text->setMaximumHeight(180);
            layout->addWidget(_text);
            connect(_text, &QPlainTextEdit::textChanged, this, [this] { _changed(); });
        }
        else if (hint == "integer" || hint == "number"
                 || (hint.isEmpty() && (field.type == "integer" || field.type == "number")))
        {
            constexpr double exactLimit = 9007199254740991.0;
            double           minimum    = field.definition.value("minimum", -exactLimit).toDouble();
            double           maximum    = field.definition.value("maximum", exactLimit).toDouble();
            const bool       integer    = field.type == "integer" || hint == "integer";
            if (field.definition.contains("exclusiveMinimum"))
            {
                const double bound = field.definition.value("exclusiveMinimum").toDouble();
                minimum = std::max(minimum, integer ? std::floor(bound) + 1 : std::nextafter(bound, exactLimit));
            }
            if (field.definition.contains("exclusiveMaximum"))
            {
                const double bound = field.definition.value("exclusiveMaximum").toDouble();
                maximum = std::min(maximum, integer ? std::ceil(bound) - 1 : std::nextafter(bound, -exactLimit));
            }
            if (integer)
            {
                minimum = std::ceil(minimum);
                maximum = std::floor(maximum);
            }
            minimum = std::clamp(minimum, -exactLimit, exactLimit);
            maximum = std::clamp(maximum, -exactLimit, exactLimit);
            // An unsatisfiable schema remains invalid in the draft; Qt requires an ordered range.
            if (minimum > maximum)
            {
                maximum = minimum;
            }
            if (integer && minimum >= std::numeric_limits<int>::min() && maximum <= std::numeric_limits<int>::max())
            {
                _integer = new NumericSpinBox<QSpinBox>(this);
                _integer->setLocale(QLocale::c());
                _integer->setRange(static_cast<int>(minimum), static_cast<int>(maximum));
                layout->addWidget(_integer);
                _line = _integer->findChild<QLineEdit*>();
            }
            else
            {
                _number = new NumberSpinBox(this);
                if (integer)
                {
                    _number->setDecimals(0);
                }
                _number->setRange(minimum, maximum);
                layout->addWidget(_number);
                _line = _number->findChild<QLineEdit*>();
            }
            auto restoreOriginal = [this] {
                if (_untouched)
                {
                    const QSignalBlocker blocker(_line);
                    _line->setText(_value.typeId() == QMetaType::Double ? QString::number(_value.toDouble(), 'g', 17) :
                                                                          _value.toString());
                }
            };
            if (_integer)
            {
                _integer->setSteppedCallback([this] { _changed(); });
                _integer->setActivatedCallback(restoreOriginal);
                connect(_integer, &QSpinBox::valueChanged, this, [this] {
                    if (!_integer->normalizing())
                    {
                        _changed();
                    }
                });
            }
            if (_number)
            {
                _number->setSteppedCallback([this] { _changed(); });
                _number->setActivatedCallback(restoreOriginal);
                connect(_number, &QDoubleSpinBox::valueChanged, this, [this] {
                    if (!_number->normalizing())
                    {
                        _changed();
                    }
                });
            }
            _line->installEventFilter(this);
            (_integer ? static_cast<QAbstractSpinBox*>(_integer) : _number)->installEventFilter(this);
            connect(_line, &QLineEdit::textChanged, this, [this] {
                if (!(_integer ? _integer->normalizing() : _number->normalizing()))
                {
                    _changed();
                }
            });
        }
        else if (hint == "color")
        {
            _picker = new QToolButton(this);
            _picker->setObjectName("settingsPicker");
            _picker->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            _picker->setToolTip(tr("Choose color"));
            _picker->setAccessibleName(_picker->toolTip());
            setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
            layout->addWidget(_picker);
            connect(_picker, &QToolButton::clicked, this, [this] {
                const QPointer<BuiltinEditor> editor(this);
                QPointer<QColorDialog>        dialog = new QColorDialog(QColor(_value.toString()), this);
                dialog->setOption(QColorDialog::DontUseNativeDialog);
                dialog->setWindowTitle(tr("Choose color"));
                dialog->adjustSize();
                const int result = dialog->exec();
                if (editor && dialog && result == QDialog::Accepted && dialog->selectedColor().isValid())
                {
                    const auto selected = dialog->selectedColor().name(QColor::HexRgb);
                    editor->_value      = selected;
                    editor->_changed();
                }
                delete dialog.data();
            });
        }
        else
        {
            _line = new QLineEdit(this);
            if (hint == "password")
            {
                _line->setEchoMode(QLineEdit::Password);
            }
            layout->addWidget(_line);
            connect(_line, &QLineEdit::textChanged, this, [this] { _changed(); });
        }
    }

    QVariant value() const override
    {
        if (_untouched || _picker)
        {
            return _value;
        }
        if (_combo)
        {
            return _combo->currentData();
        }
        if (_check)
        {
            return _check->isChecked();
        }
        const QString text = _line ? _line->text() : _text->toPlainText();
        if (_yaml())
        {
            try
            {
                return SettingsSchema::parseValue(text.toUtf8());
            }
            catch (const std::exception&)
            {
                return text;
            }
        }
        if (_field.type == "integer")
        {
            bool       ok          = false;
            const auto signedValue = text.toLongLong(&ok);
            if (ok)
            {
                return QVariant::fromValue(signedValue);
            }
            if (!text.startsWith('-'))
            {
                const auto unsignedValue = text.toULongLong(&ok);
                if (ok)
                {
                    return QVariant::fromValue(unsignedValue);
                }
            }
            return text;
        }
        if (_field.type == "number")
        {
            bool         ok     = false;
            const double number = text.toDouble(&ok);
            if (ok && std::isfinite(number))
            {
                return number;
            }
            return text;
        }
        return text;
    }

    void setValue(const QVariant& value) override
    {
        _value     = value;
        _untouched = true;
        if (_combo)
        {
            const QSignalBlocker blocker(_combo);
            int                  index = -1;
            for (int i = 0; i < _combo->count(); ++i)
            {
                if (_combo->itemData(i).typeId() == value.typeId() && _combo->itemData(i) == value)
                {
                    index = i;
                    break;
                }
            }
            // Integer widths are not persisted; retain numeric enum identity across reloads.
            if (index < 0 && value.typeId() != QMetaType::QString)
            {
                index = _combo->findData(value);
            }
            _combo->setCurrentIndex(index);
        }
        if (_check)
        {
            const QSignalBlocker blocker(_check);
            _check->setChecked(value.toBool());
        }
        if (_line)
        {
            const QSignalBlocker blocker(_line);
            // Preserve the original text and QVariant even when Qt cannot represent a loaded value.
            if (_integer)
            {
                const QSignalBlocker spinBlocker(_integer);
                _integer->setValue(value.toInt());
            }
            if (_number)
            {
                const QSignalBlocker spinBlocker(_number);
                _number->setValue(value.toDouble());
            }
            _line->setText(value.typeId() == QMetaType::Double ? QString::number(value.toDouble(), 'g', 17) :
                                                                 value.toString());
        }
        _refreshPicker();
        if (_text)
        {
            const QSignalBlocker blocker(_text);
            _text->setPlainText((_yaml()) ? QString::fromUtf8(SettingsSchema::serializeValue(value)) :
                                            value.toString());
        }
    }

    bool hasAcceptableInput() const override
    {
        return inputError().isEmpty();
    }
    QString inputError() const override
    {
        if (_untouched || _combo || _check)
        {
            return {};
        }
        if (_field.type == "integer" && value().typeId() == QMetaType::QString)
        {
            return "Enter an integer within the supported exact range";
        }
        if (_field.type == "number" && value().typeId() == QMetaType::QString)
        {
            return "Enter a finite number";
        }
        if (_yaml())
        {
            try
            {
                SettingsSchema::parseValue(_text->toPlainText().toUtf8());
            }
            catch (const std::exception& error)
            {
                return QString::fromUtf8(error.what());
            }
        }
        return {};
    }

protected:
    bool event(QEvent* event) override
    {
        const bool result = SettingsFieldEditor::event(event);
        if (event->type() == QEvent::PaletteChange || event->type() == QEvent::DevicePixelRatioChange)
        {
            _refreshPicker();
        }
        return result;
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (_untouched && _line && (_integer || _number) && !_line->hasAcceptableInput())
        {
            const bool  focusOut = event->type() == QEvent::FocusOut;
            const auto* key      = event->type() == QEvent::KeyPress ? static_cast<QKeyEvent*>(event) : nullptr;
            const bool  confirm  = key && (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter);
            // Focus changes and confirmation must not turn a loaded invalid value into a clamped edit.
            // A real text change or a step clears _untouched and restores normal spinbox behavior.
            if (focusOut || confirm)
            {
                return true;
            }
        }
        return SettingsFieldEditor::eventFilter(watched, event);
    }

private:
    SettingsSchema::Field     _field;
    NumericSpinBox<QSpinBox>* _integer = nullptr;
    NumberSpinBox*            _number  = nullptr;
    QLineEdit*                _line    = nullptr;
    QPlainTextEdit*           _text    = nullptr;
    QComboBox*                _combo   = nullptr;
    QCheckBox*                _check   = nullptr;
    QToolButton*              _picker  = nullptr;
    QVariant                  _value;
    bool                      _untouched = true;
    bool                      _yaml() const
    {
        return _field.widget == "yaml" || _field.type == "object" || _field.type == "array"
            || (_field.widget.isEmpty() && (_field.type.isEmpty() || _field.type == "null"));
    }
    void _refreshPicker()
    {
        if (!_picker)
        {
            return;
        }
        _picker->setText(_value.toString());
        if (_field.widget != "color")
        {
            return;
        }
        const QColor color(_value.toString());
        const QSize  size(20, 16);
        const qreal  ratio = _picker->devicePixelRatioF();
        QPixmap      swatch(size * ratio);
        swatch.setDevicePixelRatio(ratio);
        swatch.fill(Qt::transparent);
        QPainter painter(&swatch);
        painter.setPen(_picker->palette().color(QPalette::ButtonText));
        painter.setBrush(color.isValid() ? color : _picker->palette().color(QPalette::Base));
        painter.drawRect(QRect(QPoint(0, 0), size - QSize(1, 1)));
        if (!color.isValid())
        {
            painter.drawText(QRect(QPoint(0, 0), size), Qt::AlignCenter, QStringLiteral("?"));
        }
        painter.end();
        _picker->setIcon(QIcon(swatch));
        _picker->setIconSize(size);
    }

    void _changed()
    {
        _refreshPicker();
        _untouched = false;
        emit valueChanged();
    }
};
class IntegerTagsEditor final : public SettingsFieldEditor
{
public:
    IntegerTagsEditor(const SettingsSchema::Field& field, QWidget* parent) :
        SettingsFieldEditor(parent), _limit(field.definition.value("maxItems", 256).toInt())
    {
        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto* contents = new QWidget(this);
        _tags          = new QHBoxLayout(contents);
        _tags->setContentsMargins(0, 0, 0, 0);
        _tags->setSizeConstraint(QLayout::SetMinAndMaxSize);
        _scroll = new QScrollArea(this);
        _scroll->setFrameShape(QFrame::NoFrame);
        _scroll->setWidgetResizable(true);
        _scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        _scroll->setWidget(contents);
        layout->addWidget(_scroll, 1);
        _input = new QLineEdit(contents);
        _input->setObjectName("tagInput");
        const auto prompt = field.presentation.value("placeholder", tr("Add number")).toString();
        _input->setPlaceholderText(prompt);
        _input->setAccessibleName(prompt);
        _input->setMinimumWidth(_input->fontMetrics().horizontalAdvance("2147483647") + 20);
        const auto items     = field.definition.value("items").toMap();
        auto*      validator = new QIntValidator(items.value("minimum", 1).toInt(),
                                                 items.value("maximum", INT_MAX).toInt(),
                                                 _input);
        auto       locale    = QLocale::c();
        locale.setNumberOptions(QLocale::RejectGroupSeparator);
        validator->setLocale(locale);
        _input->setValidator(validator);
        _tags->addWidget(_input, 1);
        _scroll->setFixedHeight(_input->sizeHint().height() + style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 6);
        _add = new QPushButton(tr("Add"), this);
        _add->setAutoDefault(false);
        _add->setObjectName("addTag");
        layout->addWidget(_add, 0, Qt::AlignVCenter);
        _scroll->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        setFixedHeight(_scroll->height());
        connect(_input, &QLineEdit::textChanged, this, [this] { _validate(); });
        connect(_add, &QPushButton::clicked, this, [this] { _append(); });
        _input->installEventFilter(this);
        _validate();
    }

    QVariant value() const override
    {
        return _values;
    }

    void setValue(const QVariant& value) override
    {
        if (_values == value.toList() && _input->text().isEmpty())
        {
            return;
        }
        _values = value.toList();
        _input->clear();
        _render();
    }

protected:
    bool eventFilter(QObject* object, QEvent* event) override
    {
        if (object == _input && event->type() == QEvent::KeyPress)
        {
            const auto key = static_cast<QKeyEvent*>(event)->key();
            if (key == Qt::Key_Return || key == Qt::Key_Enter)
            {
                _append();
                return true;
            }
        }
        return SettingsFieldEditor::eventFilter(object, event);
    }

private:
    int          _limit;
    QVariantList _values;
    QScrollArea* _scroll;
    QHBoxLayout* _tags;
    QLineEdit*   _input;
    QPushButton* _add;

    void _validate()
    {
        const auto    value     = _input->text().toInt();
        const bool    duplicate = std::any_of(_values.cbegin(), _values.cend(), [value](const QVariant& v) {
            return v.toInt() == value;
        });
        const QString reason    = _values.size() >= _limit ? tr("List is full") :
                                  duplicate                ? tr("Already in list") :
                                                             QString {};
        _add->setEnabled(reason.isEmpty() && _input->hasAcceptableInput());
        _input->setToolTip(reason);
        _add->setToolTip(reason);
    }

    void _append()
    {
        if (!_add->isEnabled())
        {
            return;
        }
        _values.append(_input->text().toInt());
        _input->clear();
        _render();
        _input->setFocus();
        QTimer::singleShot(0, this, [this] { _scroll->ensureWidgetVisible(_input); });
        emit valueChanged();
    }

    void _render()
    {
        while (_tags->count() > 1)
        {
            auto* item = _tags->takeAt(0);
            item->widget()->hide();
            item->widget()->deleteLater();
            delete item;
        }
        for (qsizetype i = 0; i < qMin<qsizetype>(_limit, _values.size()); ++i)
        {
            auto* tag = new QToolButton(_scroll->widget());
            tag->setText(_values.at(i).toString() + "  ×");
            tag->setAccessibleName(tr("Remove %1").arg(_values.at(i).toString()));
            tag->setToolTip(tag->accessibleName());
            _tags->insertWidget(i, tag);
            connect(tag, &QToolButton::clicked, this, [this, i] {
                _values.removeAt(i);
                _render();
                _input->setFocus();
                emit valueChanged();
            });
        }
        _validate();
    }
};

const QStringList builtins {"integerTags",
                            "filePath",
                            "directoryPath",
                            "boolCheckBox",
                            "stringLineEdit",
                            "enumCombo",
                            "integer",
                            "hexInteger",
                            "number",
                            "password",
                            "multiline",
                            "yaml",
                            "fontFamily",
                            "color",
                            "terminalPreview",
                            "timestampPreview"};
} // namespace

SettingsWidgetRegistry::SettingsWidgetRegistry(QObject* parent) : QObject(parent)
{
    auto catalog = std::make_shared<FontCatalog>();
    connect(qApp, &QGuiApplication::fontDatabaseChanged, this, [catalog] {
        catalog->names.clear();
        catalog->lookup.setFuture({});
        catalog->workers.clear();
        catalog->pitches.clear();
        catalog->classified = 0;
        catalog->sizes.clear();
    });
    _factories.insert("fontFamily", [catalog](const SettingsSchema::Field&, QWidget* parentWidget) {
        return new FontFamilyEditor(parentWidget, catalog);
    });
}

void SettingsWidgetRegistry::registerIcon(const QString& owner, const QString& name, const QIcon& icon)
{
    if (owner.isEmpty() || !name.startsWith(owner + ".") || name.size() == owner.size() + 1 || icon.isNull()
        || _icons.value(owner).contains(name))
    {
        throw std::invalid_argument("Invalid or duplicate plugin icon");
    }
    // Snapshot pixels while the plugin engine is live. Tree copies can survive unload.
    QIcon copy;
    for (const auto size : {iconSize, 25, 30, 40})
    {
        for (const auto mode : {QIcon::Normal, QIcon::Selected, QIcon::Disabled})
        {
            const auto pixmap = icon.pixmap(QSize(size, size), 1.0, mode == QIcon::Selected ? QIcon::Normal : mode);
            if (!pixmap.isNull())
            {
                copy.addPixmap(pixmap.copy(), mode);
            }
        }
    }
    if (copy.isNull())
    {
        throw std::invalid_argument("Empty plugin icon");
    }
    _icons[owner].insert(QString(name.constData(), name.size()), copy);
}

void SettingsWidgetRegistry::removeIcons(const QString& owner)
{
    _icons.remove(owner);
}

QIcon SettingsWidgetRegistry::navigationIcon(const QString& owner,
                                             const QString& id,
                                             const QString& name,
                                             IconRole       role) const
{
    if (!name.isEmpty())
    {
        auto result = _icons.value(owner).value(name);
        if (result.isNull() && !name.contains('/') && !name.contains('\\'))
        {
            result = Icons::icon(name);
        }
        if (!result.isNull())
        {
            return result;
        }
        qWarning().noquote() << "Unknown settings icon" << owner << id << name;
    }
    return Icons::icon(role == IconRole::Category ? "app-window" : "sliders-horizontal");
}

void SettingsWidgetRegistry::registerWidget(const QString& name, Factory factory)
{
    if (name.isEmpty() || !factory || builtins.contains(name) || _factories.contains(name))
    {
        throw std::invalid_argument("Invalid or duplicate settings widget registration");
    }
    _factories.insert(name, std::move(factory));
}

void SettingsWidgetRegistry::registerPageBody(const QString& name, Factory factory)
{
    registerWidget(name, std::move(factory));
    _bodies.insert(name);
}

void SettingsWidgetRegistry::registerPluginWidget(const QString&             name,
                                                  PluginHost::EditorFactory  factory,
                                                  PluginHost::SettingsWidget kind)
{
    if (!factory)
    {
        throw std::invalid_argument("Missing plugin settings factory");
    }
    registerWidget(name, [factory = std::move(factory)](const SettingsSchema::Field& field, QWidget* parent) {
        return new EditorAdapter(factory(field.presentation, parent), parent);
    });
    if (kind == PluginHost::SettingsWidget::Page)
    {
        _bodies.insert(name);
    }
}

SettingsFieldEditor* SettingsWidgetRegistry::createBody(SettingsFormModel& model,
                                                        const QStringList& keys,
                                                        QWidget*           parent)
{
    SettingsSchema::Field field;
    field.widget       = model.schema().widget();
    field.presentation = model.schema().presentation();
    if (!isPageBody(field.widget))
    {
        throw std::invalid_argument("Expected a page factory");
    }
    std::unique_ptr<SettingsFieldEditor> body(create(field, parent));
    const auto                           refresh = [editor = body.get(), &model, keys] {
        QVariantMap values;
        for (const auto& key : keys)
        {
            if (const auto* item = model.schema().field(key); item && model.isActive(key))
            {
                values.insert(item->settingsPath, model.value(key));
            }
        }
        const QSignalBlocker block(editor);
        editor->setValue(values);
    };
    refresh();
    connect(&model, &SettingsFormModel::fieldChanged, body.get(), refresh);
    connect(body.get(), &SettingsFieldEditor::valueChanged, &model, [editor = body.get(), &model, keys] {
        const auto values = editor->value().toMap();
        for (const auto& key : keys)
        {
            const auto* item = model.schema().field(key);
            if (item && !item->readOnly && model.isActive(key) && values.contains(item->settingsPath)
                && model.value(key) != values.value(item->settingsPath))
            {
                model.setValue(key, values.value(item->settingsPath));
            }
        }
    });
    return body.release();
}

bool SettingsWidgetRegistry::isPageBody(const QString& name) const
{
    return _bodies.contains(name);
}

bool SettingsWidgetRegistry::inUse(const QString& name) const
{
    const auto widgets = _live.value(name);
    return std::any_of(widgets.cbegin(), widgets.cend(), [](const auto& widget) { return !widget.isNull(); });
}

bool SettingsWidgetRegistry::unregisterWidget(const QString& name)
{
    if (builtins.contains(name))
    {
        return false;
    }
    for (const auto& editor : _live.value(name))
    {
        if (editor)
        {
            throw std::logic_error("Close settings forms before unregistering their widget factory");
        }
    }
    _bodies.remove(name);
    _live.remove(name);
    return _factories.remove(name) != 0;
}

void SettingsWidgetRegistry::checkWidget(const QString& name) const
{
    if (!name.isEmpty() && !builtins.contains(name) && !_factories.contains(name))
    {
        throw std::invalid_argument(("Unknown settings widget: " + name).toStdString());
    }
}

SettingsFieldEditor* SettingsWidgetRegistry::create(const SettingsSchema::Field& field, QWidget* parent)
{
    if (_factories.contains(field.widget))
    {
        auto* editor = _factories.value(field.widget)(field, parent);
        if (!editor)
        {
            throw std::runtime_error("Settings widget factory returned null");
        }
        editor->setParent(parent);
        _live[field.widget].removeIf([](const auto& item) { return item.isNull(); });
        _live[field.widget].append(editor);
        return editor;
    }
    checkWidget(field.widget);
    if (field.widget == "integerTags")
    {
        return new IntegerTagsEditor(field, parent);
    }
    if (field.widget == "filePath" || field.widget == "directoryPath")
    {
        return new PathEditor(field, parent);
    }
    if (field.widget == "timestampPreview")
    {
        return new TimestampPreviewEditor(parent);
    }
    if (field.widget == "terminalPreview")
    {
        return new TerminalPreviewEditor(field, parent);
    }
    if (field.widget == "hexInteger")
    {
        return new HexIntegerEditor(field, parent);
    }
    return new BuiltinEditor(field, parent);
}
