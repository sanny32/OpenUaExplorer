// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_nodesetexporter.cpp
/// \brief Verifies NodeSet2 namespace resolution and value encoding.
///

#include <QFile>
#include <QOpcUaArgument>
#include <QOpcUaEnumDefinition>
#include <QOpcUaEnumField>
#include <QOpcUaStructureDefinition>
#include <QOpcUaStructureField>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QXmlStreamReader>

#include "opcua/nodesetcrawler.h"

namespace {
const QStringList uris{"http://opcfoundation.org/UA/", "urn:unused", "urn:plant", "urn:signals"};

///
/// \brief Builds a cross-namespace hierarchy with an independent BrowseName namespace.
///
QList<NodeSet::Node> sample()
{
    NodeSet::Node root;
    root.id = "ns=2;s=A;B";
    root.kind = QOpcUa::NodeClass::Object;
    root.name = {2, "Pump"};
    root.displayName = "A & B";
    root.parents = {{"i=35", "i=85"}};
    root.typeDefinition = "ns=0;i=58";

    NodeSet::Node variable;
    variable.id = "ns=3;i=101";
    variable.kind = QOpcUa::NodeClass::Variable;
    variable.name = {2, "Speed"};
    variable.displayName = "Speed";
    variable.parents = {{"ns=0;i=47", root.id}};
    variable.typeDefinition = "i=63";
    variable.access = 3;
    variable.dataType = "ns=0;i=11";
    variable.rank = 1;
    variable.dimensions = {"2"};
    variable.value = QVariantList{2.5, 4.0};
    NodeSet::Node mode;
    mode.id = "ns=3;i=3000";
    mode.name = {3, "Mode"};
    mode.displayName = "Mode";
    mode.kind = QOpcUa::NodeClass::DataType;
    mode.parents = {{"i=45", "i=29"}};
    QOpcUaEnumField field;
    field.setName("Running");
    field.setValue(1);
    QOpcUaEnumDefinition definition;
    definition.setFields({field});
    mode.definition = definition;

    NodeSet::Node state;
    state.id = "ns=3;i=102";
    state.name = {3, "State"};
    state.displayName = "State";
    state.kind = QOpcUa::NodeClass::Variable;
    state.dataType = mode.id;
    state.parents = variable.parents;
    state.typeDefinition = "i=63";
    state.value = 1;
    return {root, variable, mode, state};
}

///
/// \brief Reads back the bytes committed by the production writer.
///
QByteArray contents(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}
}

class TestNodeSetExporter : public QObject
{
    Q_OBJECT
private slots:
    void snapshot();
    void nullTypeDefinitions();
    void failedSavePreservesFile();
    void unsupportedValue();
    void structureFields();
    void signatureAndParents();
    void disconnected();
};

///
/// \brief Checks the XML structure as well as file-local identifiers.
///
void TestNodeSetExporter::snapshot()
{
    QTemporaryDir directory;
    const auto path = directory.filePath("model.xml");
    int omitted = 0;
    QCOMPARE(NodeSet::save(path, uris, sample(), omitted), QString());
    QCOMPARE(omitted, 0);
    const auto xml = contents(path);
    QXmlStreamReader reader(xml);
    while (!reader.atEnd())
        reader.readNext();
    QVERIFY2(!reader.hasError(), qPrintable(reader.errorString()));
    QVERIFY(!xml.contains("urn:unused"));
    QCOMPARE(xml.count("<Model "), 2);
    QVERIFY(xml.contains("NodeId=\"ns=2;s=A;B\""));
    QVERIFY(xml.contains("NodeId=\"ns=1;i=101\" BrowseName=\"2:Speed\""));
    QVERIFY(xml.contains("A &amp; B"));
    QVERIFY(xml.contains("<Field Name=\"Running\" Value=\"1\""));
    QVERIFY(xml.contains("<uax:Int32>1</uax:Int32>"));
    QVERIFY(xml.contains("ReferenceType=\"i=47\" IsForward=\"false\">ns=2;s=A;B"));
    QVERIFY(xml.contains("ArrayDimensions=\"2\" AccessLevel=\"3\""));
    QVERIFY(xml.contains("<uax:ListOfDouble>"));
    QVERIFY(xml.contains("<uax:Double>2.5</uax:Double>"));
}

///
/// \brief Null browse results must not produce HasTypeDefinition references to the null NodeId.
///
void TestNodeSetExporter::nullTypeDefinitions()
{
    auto nodes = sample();
    nodes[0].typeDefinition = "ns=0;i=0";
    nodes[1].typeDefinition = "i=0";
    nodes.last().typeDefinition = "ns=0;i=68";
    QTemporaryDir directory;
    const auto path = directory.filePath("model.xml");
    int omitted = 0;
    QCOMPARE(NodeSet::save(path, uris, nodes, omitted), QString());
    const auto xml = contents(path);
    QCOMPARE(xml.count("ReferenceType=\"i=40\""), 3);
    QVERIFY(xml.contains("ReferenceType=\"i=40\">i=58</Reference>"));
    QVERIFY(xml.contains("ReferenceType=\"i=40\">i=63</Reference>"));
    QVERIFY(xml.contains("ReferenceType=\"i=40\">i=68</Reference>"));

    nodes[0].typeDefinition.clear();
    nodes[1].typeDefinition.clear();
    QCOMPARE(NodeSet::save(path, uris, nodes, omitted), QString());
    QCOMPARE(contents(path), xml);
}

///
/// \brief A missing namespace or an empty branch must not truncate an older snapshot.
///
void TestNodeSetExporter::failedSavePreservesFile()
{
    QTemporaryDir directory;
    const auto path = directory.filePath("model.xml");
    int omitted = 0;
    QVERIFY(NodeSet::save(path, uris, sample(), omitted).isEmpty());
    const auto before = contents(path);
    QVERIFY(!NodeSet::save(path, uris.mid(0, 3), sample(), omitted).isEmpty());
    QVERIFY(!NodeSet::save(path, uris, {}, omitted).isEmpty());
    QCOMPARE(contents(path), before);
}

///
/// \brief Unsupported values leave the variable declaration available for simulation.
///
void TestNodeSetExporter::unsupportedValue()
{
    QTemporaryDir directory;
    const auto path = directory.filePath("model.xml");
    auto nodes = sample();
    nodes.last().dataType = "i=22";
    nodes[1].value.clear();
    int omitted = 0;
    QVERIFY(NodeSet::save(path, uris, nodes, omitted).isEmpty());
    QCOMPARE(omitted, 1);
    QVERIFY(!contents(path).contains("<Value>"));
    QVERIFY(contents(path).contains("<UAVariable"));
}

///
/// \brief Preserves the declared shape of a structure member independently of variable dimensions.
///
void TestNodeSetExporter::structureFields()
{
    auto nodes = sample();
    auto &type = nodes[2];
    type.parents.first().target = "i=22";
    QOpcUaStructureField field;
    field.setName("Samples");
    field.setDataType("ns=0;i=11");
    field.setValueRank(2);
    field.setArrayDimensions({2, 3});
    QOpcUaStructureDefinition definition;
    definition.setFields({field});
    type.definition = definition;
    QTemporaryDir directory;
    const auto path = directory.filePath("model.xml");
    int omitted = 0;
    QVERIFY(NodeSet::save(path, uris, nodes, omitted).isEmpty());
    QVERIFY(contents(path).contains("Name=\"Samples\" DataType=\"i=11\" ValueRank=\"2\" ArrayDimensions=\"2,3\""));
    QCOMPARE(omitted, 1);
}

///
/// \brief Keeps shared methods and the argument type encoded inside an extension object.
///
void TestNodeSetExporter::signatureAndParents()
{
    auto nodes = sample();
    NodeSet::Node method;
    method.id = "ns=2;i=900";
    method.kind = QOpcUa::NodeClass::Method;
    method.typeDefinition = "ns=0;i=0";
    method.name = {2, "Run"};
    method.displayName = "Run";
    method.parents = {{"i=47", nodes.first().id}, {"i=47", "i=85"}};
    nodes.append(method);
    NodeSet::Node arguments;
    arguments.id = "ns=2;i=901";
    arguments.name = {0, "InputArguments"};
    arguments.displayName = arguments.name.name();
    arguments.kind = QOpcUa::NodeClass::Variable;
    arguments.dataType = "i=296";
    arguments.typeDefinition = "i=68";
    arguments.rank = 1;
    arguments.parents = {{"i=46", method.id}};
    arguments.value = QOpcUaArgument("Mode", "ns=3;i=3000", -1, {}, {});
    nodes.append(arguments);
    QTemporaryDir directory;
    const auto path = directory.filePath("model.xml");
    int omitted = 0;
    QVERIFY(NodeSet::save(path, uris, nodes, omitted).isEmpty());
    const auto xml = contents(path);
    QCOMPARE(xml.count("<UAMethod "), 1);
    QVERIFY(!xml.contains("ReferenceType=\"i=40\">i=0</Reference>"));
    QCOMPARE(xml.count("ReferenceType=\"i=47\""), 4);
    QVERIFY(xml.contains("<uax:ListOfExtensionObject>"));
    QVERIFY(xml.contains("<uax:Identifier>ns=1;i=3000</uax:Identifier>"));
}

///
/// \brief No file is created if the session has already ended.
///
void TestNodeSetExporter::disconnected()
{
    QTemporaryDir directory;
    const auto path = directory.filePath("model.xml");
    NodeSetCrawler job(nullptr, 1000, this);
    QSignalSpy finished(&job, &NodeSetCrawler::finished);
    job.start({}, path);
    QCOMPARE(finished.size(), 1);
    QVERIFY(!finished.first().first().toString().isEmpty());
    QVERIFY(!QFile::exists(path));
}

QTEST_GUILESS_MAIN(TestNodeSetExporter)
#include "test_nodesetexporter.moc"
