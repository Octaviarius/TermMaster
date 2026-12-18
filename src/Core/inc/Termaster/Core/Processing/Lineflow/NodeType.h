#pragma once

#include <QRegularExpression>
#include <QSet>
#include <Termaster/Core/Processing/Lineflow/Properties.h>
#include <Termaster/Core/Processing/Lineflow/Runtime.h>
#include <algorithm>
#include <concepts>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace termaster::lineflow
{
enum class Flow
{
    Rx,
    Tx
};

class Registry;

/** Builds metadata and typed dispatch bindings without constructing a processor. */
template <class T>
class NodeType
{
    friend class Registry;
    friend class Runtime<T>;
    using Destination = Output T::*;
    using Handler     = std::function<QList<QByteArray>(T&, QByteArray)>;

    struct Port
    {
        QString                                                id;
        QString                                                label;
        std::optional<Flow>                                    direction;
        Destination                                            target = nullptr;
        Handler                                                invoke;
        std::function<Task<QList<QByteArray>>(T&, QByteArray)> async;
        bool                                                   independent = false;
        bool                                                   produces    = false;
        int                                                    returnIndex = -1;
    };

public:
    template <bool IsInput>
    class PortBuilder
    {
    public:
        PortBuilder(NodeType& owner, size_t index) : _owner(owner), _index(index)
        {
        }

        PortBuilder& title(const QString& text)
        {
            _port().label = text;
            return *this;
        }

        PortBuilder& flow(Flow direction)
        {
            _port().direction = direction;
            return *this;
        }

        /** Lifetime output, even when a new input detects an overdue timer. */
        PortBuilder& independent()
            requires(!IsInput)
        {
            _port().independent = true;
            return *this;
        }

        PortBuilder& returns(Destination output)
            requires IsInput
        {
            auto& port = _port();
            if (!output || port.target)
            {
                _owner._invalid(port.id, "invalid or repeated return binding");
            }
            port.target = output;
            return *this;
        }

    private:
        NodeType& _owner;
        size_t    _index;

        Port& _port()
        {
            return (IsInput ? _owner._inputs : _owner._outputs).at(_index);
        }
    };

    class ChildBuilder
    {
    public:
        ChildBuilder(NodeType& owner, QString alias) : _owner(owner), _alias(std::move(alias))
        {
        }
        ChildBuilder& configuration(const QVariantMap& config)
        {
            auto children = _owner._type.definition.value("children").toMap();
            auto child    = children.value(_alias).toMap();
            child.insert("configuration", config);
            children.insert(_alias, child);
            _owner._type.definition.insert("children", children);
            return *this;
        }

    private:
        NodeType& _owner;
        QString   _alias;
    };

    ChildBuilder child(const QString& alias, Node T::* member, const QString& id)
    {
        _claim(alias);
        if (!member || id.isEmpty() || alias.contains('/') || alias == "children"
            || _children.values().contains(member))
        {
            _invalid(alias, "invalid or duplicate child binding");
        }
        _children.insert(alias, member);
        auto children = _type.definition.value("children").toMap();
        children.insert(alias,
                        QVariantMap {
                            {           "id",             id},
                            {"configuration", QVariantMap {}}
        });
        _type.definition.insert("children", children);
        if (!_type.references.contains(id))
        {
            _type.references.append(id);
        }
        return ChildBuilder(*this, alias);
    }

    NodeType& id(const QString& value)
    {
        _type.id = value;
        return *this;
    }
    NodeType& name(const QString& value)
    {
        _type.title = value;
        return *this;
    }
    NodeType& group(const QString& value)
    {
        _type.group = value;
        return *this;
    }
    /** Reuse a complete settings document, including conditional editors, for a native algorithm. */
    using Configure = std::function<void(T&, QVariantMap&, const ::Processor::Limits&)>;
    NodeType& configure(Configure configure)
    {
        if (!configure || _configure)
        {
            _invalid({}, "missing or repeated configuration binding");
        }
        _configure = std::move(configure);
        return *this;
    }
    NodeType& settingsSchema(QByteArray schema, Configure configure = {})
    {
        if (schema.isEmpty() || !_type.settingsSchema.isEmpty())
        {
            _invalid({}, "empty or duplicate settings schema");
        }
        _type.settingsSchema = std::move(schema);
        if (configure)
        {
            this->configure(std::move(configure));
        }
        return *this;
    }

    /** Reject subsequent input on both ports after a processing failure. */
    NodeType& failStop()
    {
        _failStop = true;
        return *this;
    }
    NodeType& composition(QString kind, QVariantMap definition, QVariantMap editor)
    {
        if (kind.isEmpty() || !_type.definition.isEmpty())
        {
            _invalid({}, "invalid or repeated composition");
        }
        _type.kind       = std::move(kind);
        _type.definition = std::move(definition);
        _type.editor     = std::move(editor);
        return *this;
    }

    NodeType& description(const QString& value)
    {
        _type.editor.insert("description", value);
        return *this;
    }
    NodeType& icon(const QString& value)
    {
        _type.editor.insert("icon", value);
        return *this;
    }
    NodeType& version(const QString& value)
    {
        _type.editor.insert("version", value);
        return *this;
    }
    NodeType& author(const QString& value)
    {
        _type.editor.insert("author", value);
        return *this;
    }
    NodeType& help(const QString& value)
    {
        _type.editor.insert("helpTopic", value);
        return *this;
    }
    NodeType& keywords(const QStringList& value)
    {
        _type.editor.insert("keywords", value);
        return *this;
    }

    /** A language provider owns dispatch and execution. Ports are ordered Rx, then Tx. */
    ProcessorCatalog::Type provider(const QStringList&              inputs,
                                    const QStringList&              outputs,
                                    QVariantMap                     defaults,
                                    QVariantMap                     editor,
                                    ProcessorCatalog::Type::Factory factory) &&
        requires(!std::derived_from<T, Processor>)
    {
        if (!factory || _type.settingsSchema.isEmpty() || !_inputs.empty() || !_outputs.empty() || !_children.isEmpty()
            || _configure)
        {
            _invalid({}, "provider requires an independent factory, ports and settings schema");
        }
        const auto append = [](std::vector<Port>& ports, const QStringList& names) {
            for (const auto& name : names)
            {
                auto& port = ports.emplace_back();
                port.id = port.label = name;
                port.direction       = ports.size() == 1 ? Flow::Rx : Flow::Tx;
            }
        };
        append(_inputs, inputs);
        append(_outputs, outputs);
        _finalize();
        _type.defaults = std::move(defaults);
        _type.editor.insert(editor);
        _type.create = std::move(factory);
        return std::move(_type);
    }

    template <class R, class C>
        requires std::derived_from<T, C>
    PortBuilder<true> input(const QString& key, R (C::*method)(QByteArray))
    {
        if (!method)
        {
            _invalid(key, "null handler");
        }
        return _input<R>(key, [method](T& self, QByteArray bytes) { return (self.*method)(std::move(bytes)); });
    }

    template <class R, class C>
        requires std::derived_from<T, C>
    PortBuilder<true> input(const QString& key, R (C::*method)(QByteArray) const)
    {
        if (!method)
        {
            _invalid(key, "null handler");
        }
        return _input<R>(key, [method](T& self, QByteArray bytes) { return (self.*method)(std::move(bytes)); });
    }

    template <class F>
        requires std::is_empty_v<F> && std::invocable<F, QByteArray>
    PortBuilder<true> input(const QString& key, F fn)
    {
        using R                   = std::invoke_result_t<F, QByteArray>;
        R (*function)(QByteArray) = fn;
        return _input<R>(key, [function](T&, QByteArray bytes) { return function(std::move(bytes)); });
    }

    template <class M, class C>
        requires std::derived_from<T, C>
    auto property(const QString& key, M C::* member)
    {
        _claim(key);
        return _properties.add(key, static_cast<M T::*>(member));
    }

    PortBuilder<false> output(const QString& key, Destination member)
    {
        _claim(key);
        if (!member
            || std::any_of(_outputs.begin(), _outputs.end(), [member](const Port& p) { return p.target == member; }))
        {
            _invalid(key, "null or duplicate output member");
        }
        auto& port  = _outputs.emplace_back();
        port.id     = key;
        port.target = member;
        return {*this, _outputs.size() - 1};
    }

private:
    ProcessorCatalog::Type       _type;
    bool                         _failStop = false;
    std::shared_ptr<ManualClock> _clock;
    QSet<QString>                _ids;
    QMap<QString, Node T::*>     _children;
    Properties<T>                _properties;
    Configure                    _configure;
    std::vector<Port>            _inputs;
    std::vector<Port>            _outputs;

    [[noreturn]] void _invalid(const QString& key, const char* reason) const
    {
        throw std::invalid_argument(QString("%1/%2: %3").arg(_type.id, key, QString::fromLatin1(reason)).toStdString());
    }

    void _claim(const QString& key)
    {
        if (key.isEmpty() || key.size() > 128 || key.trimmed() != key || key.contains(QChar::Null)
            || _ids.contains(key))
        {
            _invalid(key, "invalid or duplicate local ID");
        }
        _ids.insert(key);
    }

    template <class R>
    static QList<QByteArray> _packets(R value)
    {
        if constexpr (std::same_as<R, std::optional<QByteArray>>)
        {
            if (!value)
            {
                return {};
            }
            return {std::move(*value)};
        }
        else if constexpr (std::same_as<R, QByteArray>)
        {
            return {std::move(value)};
        }
        else
        {
            return value;
        }
    }

    template <class R>
    static Task<QList<QByteArray>> _collect(Task<R> task)
    {
        if constexpr (std::same_as<R, void>)
        {
            co_await std::move(task);
            co_return QList<QByteArray> {};
        }
        else
        {
            co_return _packets(co_await std::move(task));
        }
    }

    template <class R>
    static R _result(Task<R>*);
    template <class R>
    static R _result(R*);

    template <class R, class F>
    PortBuilder<true> _input(const QString& key, F fn)
    {
        using Value = decltype(_result(static_cast<R*>(nullptr)));
        static_assert(std::same_as<Value, void> || std::same_as<Value, QByteArray>
                          || std::same_as<Value, QList<QByteArray>> || std::same_as<Value, std::optional<QByteArray>>,
                      "Unsupported Lineflow handler result");
        _claim(key);
        auto& port    = _inputs.emplace_back();
        port.id       = key;
        port.produces = !std::same_as<Value, void>;
        if constexpr (std::same_as<R, Task<Value>>)
        {
            port.async = [fn](T& self, QByteArray data) { return _collect(fn(self, std::move(data))); };
        }
        else
        {
            port.invoke = [fn](T& self, QByteArray data) -> QList<QByteArray> {
                if constexpr (std::same_as<R, void>)
                {
                    fn(self, std::move(data));
                    return {};
                }
                else
                {
                    return _packets(fn(self, std::move(data)));
                }
            };
        }
        return {*this, _inputs.size() - 1};
    }

    QStringList _normalize(std::vector<Port>& ports)
    {
        if (ports.size() == 2)
        {
            if (!ports[0].direction || !ports[1].direction || ports[0].direction == ports[1].direction)
            {
                _invalid(ports[0].id, "paired ports require one Rx and one Tx");
            }
            if (ports[0].direction == Flow::Tx)
            {
                std::swap(ports[0], ports[1]);
            }
        }
        QStringList names;
        for (auto& port : ports)
        {
            if (port.direction && port.direction != Flow::Rx && port.direction != Flow::Tx)
            {
                _invalid(port.id, "unknown flow");
            }
            if (port.label.isNull())
            {
                port.label    = port.id.toLower().replace('_', ' ');
                port.label[0] = port.label.front().toUpper();
            }
            if (port.label.isEmpty() || port.label.size() > 128 || port.label != port.label.trimmed()
                || names.contains(port.label) || std::any_of(port.label.cbegin(), port.label.cend(), [](QChar c) {
                       return c.category() == QChar::Other_Control || c.category() == QChar::Separator_Line
                           || c.category() == QChar::Separator_Paragraph;
                   }))
            {
                _invalid(port.id, "invalid or duplicate port title");
            }
            names.append(port.label);
        }
        return names;
    }

    void _finalize()
    {
        static const QRegularExpression pattern("\\A[A-Za-z0-9][A-Za-z0-9_.-]{0,127}\\z");
        if (!pattern.match(_type.id).hasMatch() || _type.title.trimmed().isEmpty() || _type.title.size() > 256
            || _type.title.contains(QChar::Null))
        {
            _invalid({}, "missing or invalid node ID or name");
        }
        if (_inputs.empty() || _inputs.size() > 2 || _inputs.size() != _outputs.size())
        {
            _invalid({}, "expected 1x1 or 2x2 ports");
        }
        auto generated = _properties.schema(_type.title, _type.defaults);
        if (_type.settingsSchema.isEmpty())
        {
            _type.settingsSchema = std::move(generated);
        }
        else if (!_type.defaults.isEmpty())
        {
            _invalid({}, "cannot combine a complete settings schema with typed fields");
        }
        if (!_children.isEmpty() && _type.defaults.contains("children"))
        {
            _invalid("children", "reserved child configuration key");
        }
        _type.inputNames  = _normalize(_inputs);
        _type.outputNames = _normalize(_outputs);
        _type.inputCount  = int(_inputs.size());
        _type.outputCount = int(_outputs.size());
        for (auto& input : _inputs)
        {
            if (input.produces && !input.target)
            {
                _invalid(input.id, "returned packets require an output");
            }
            if (!input.target)
            {
                continue;
            }
            const auto it = std::find_if(_outputs.begin(), _outputs.end(), [&input](const Port& port) {
                return port.target == input.target;
            });
            if (it == _outputs.end())
            {
                _invalid(input.id, "unregistered return output");
            }
            input.returnIndex = int(it - _outputs.begin());
        }
    }
};

class Registry
{
public:
    explicit Registry(std::shared_ptr<ManualClock> clock = {}) : _clock(std::move(clock))
    {
    }

    template <std::derived_from<Processor> T, class... Args>
    void add(Args&&... args)
    {
        NodeType<T> node;
        node._clock = _clock;
        T::describe(node, std::forward<Args>(args)...);
        node._finalize();
        if (std::any_of(_types.cbegin(), _types.cend(), [&node](const auto& entry) {
                return entry.id == node._type.id;
            }))
        {
            throw std::invalid_argument("Duplicate Lineflow node ID: " + node._type.id.toStdString());
        }
        auto plan   = std::make_shared<const NodeType<T>>(std::move(node));
        auto type   = plan->_type;
        type.create = [plan](const QVariantMap& values, const ::Processor::Limits& limits, QString* error) {
            return Runtime<T>::create(plan, values, limits, error);
        };
        if (!plan->_children.isEmpty())
        {
            type.bindChildren = [plan](const ProcessorCatalog::Provider::References& factories) {
                return [plan, factories](const QVariantMap& values, const ::Processor::Limits& limits, QString* error) {
                    return Runtime<T>::create(plan, values, limits, error, factories);
                };
            };
        }
        _types.append(std::move(type));
    }
    /** Publish the prepared batch without disturbing existing entries on a conflict. */
    void publish(ProcessorCatalog& catalog, const QString& owner) const
    {
        qsizetype published = 0;
        try
        {
            for (const auto& type : _types)
            {
                catalog.registerType(owner, type);
                ++published;
            }
        }
        catch (...)
        {
            while (published > 0)
            {
                catalog.unregisterType(owner, _types.at(--published).id);
            }
            throw;
        }
    }

    QList<ProcessorCatalog::Type> types() const
    {
        return _types;
    }

private:
    std::shared_ptr<ManualClock>  _clock;
    QList<ProcessorCatalog::Type> _types;
};
} // namespace termaster::lineflow
