#include <QList>
#include <Termaster/Lineflow.h>
#include <optional>

namespace lf = termaster::lineflow;

struct Other
{
    QByteArray receive(QByteArray);
    lf::Output output;
};

class Sample final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Sample>& node)
    {
#if TEST_CASE == 1
        node.input("input", &Other::receive);
#elif TEST_CASE == 2
        node.input("input", &Sample::wrongArgument);
#elif TEST_CASE == 3
        node.input("input", &Sample::wrongReturn);
#elif TEST_CASE == 4
        node.output("output", &Sample::notOutput);
#elif TEST_CASE == 5
        node.output("output", &Other::output);
#elif TEST_CASE == 6
        node.input("input", &Sample::borrowedArgument);
#elif TEST_CASE == 7
        node.input("input", &Sample::twoArguments);
#else
        node.input("void", &Sample::discard);
        node.input("single", &Sample::single).returns(&Sample::output);
        node.input("many", &Sample::many).returns(&Sample::output);
        node.input("optional", &Sample::maybe).returns(&Sample::output);
        node.output("output", &Sample::output);
#endif
    }

private:
    lf::Output output;
    int        notOutput = 0;

    void                      discard(QByteArray);
    QByteArray                single(QByteArray);
    QList<QByteArray>         many(QByteArray);
    std::optional<QByteArray> maybe(QByteArray);
    QByteArray                wrongArgument(int);
    int                       wrongReturn(QByteArray);
    QByteArray                borrowedArgument(const QByteArray&);
    QByteArray                twoArguments(QByteArray, int);
};
