// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file nodesetexporter.cpp
/// \brief Encodes server snapshots as OPC UA NodeSet2 XML.
///

#include "nodesetexporter.h"

#include <QCoreApplication>
#include <QBuffer>
#include <QOpcUaArgument>
#include <QOpcUaEnumDefinition>
#include <QOpcUaMultiDimensionalArray>
#include <QOpcUaStructureDefinition>
#include <QOpcUaStructureField>
#include <QOpcUaEnumField>
#include <QSaveFile>
#include <QUuid>
#include <QXmlStreamWriter>

namespace NodeSet {
namespace {

using Kind = QOpcUa::NodeClass;

class Writer
{
    Q_DECLARE_TR_FUNCTIONS(NodeSetExporter)
public:
    QString write(QIODevice *device, const QStringList &uris, const QList<Node> &nodes, int &omitted);

private:
    int index(quint16 source);
    QString id(const QString &source);
    QString name(const Node &node);
    void reference(const QString &type, const QString &target, bool inverse);
    void instance(const Node &node);
    void definition(const Node &node);
    bool value(const Node &node);
    void argument(const QOpcUaArgument &arg);

    QXmlStreamWriter xml;
    QList<quint16> namespaces{0};
    QHash<QString, QString> baseTypes;
    bool invalid = false;
};

///
/// \brief Assigns contiguous file indexes in order of first use.
///
int Writer::index(quint16 source)
{
    int result = namespaces.indexOf(source);
    if (result >= 0)
        return result;
    namespaces.append(source);
    return namespaces.size() - 1;
}

///
/// \brief Remaps only the namespace prefix, preserving semicolons in string identifiers.
///
QString Writer::id(const QString &source)
{
    quint16 ns = 0;
    if (!QOpcUa::nodeIdStringSplit(source, &ns, nullptr, nullptr))
        invalid = true;
    const QString suffix = source.startsWith("ns=") ? source.mid(source.indexOf(';') + 1) : source;
    return ns ? QString("ns=%1;").arg(index(ns)) + suffix : suffix;
}

///
/// \brief Preserves the BrowseName namespace independently of the NodeId.
///
QString Writer::name(const Node &node)
{
    const int ns = index(node.name.namespaceIndex());
    return ns ? QString::number(ns) + ':' + node.name.name() : node.name.name();
}

///
/// \brief Encodes the direction relative to the enclosing node.
///
void Writer::reference(const QString &type, const QString &target, bool inverse)
{
    xml.writeStartElement("Reference");
    xml.writeAttribute("ReferenceType", id(type));
    if (inverse)
        xml.writeAttribute("IsForward", "false");
    xml.writeCharacters(id(target));
    xml.writeEndElement();
}

///
/// \brief Encodes argument metadata even when live process values are excluded.
///
void Writer::argument(const QOpcUaArgument &arg)
{
    xml.writeStartElement("uax:TypeId");
    xml.writeTextElement("uax:Identifier", "i=297");
    xml.writeEndElement();
    xml.writeStartElement("uax:Body");
    xml.writeStartElement("uax:Argument");
    xml.writeTextElement("uax:Name", arg.name());
    xml.writeStartElement("uax:DataType");
    xml.writeTextElement("uax:Identifier", id(arg.dataTypeId()));
    xml.writeEndElement();
    xml.writeTextElement("uax:ValueRank", QString::number(arg.valueRank()));
    xml.writeStartElement("uax:ArrayDimensions");
    for (auto size : arg.arrayDimensions())
        xml.writeTextElement("uax:UInt32", QString::number(size));
    xml.writeEndElement();
    xml.writeStartElement("uax:Description");
    xml.writeTextElement("uax:Text", arg.description().text());
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeEndElement();
}

///
/// \brief Uses XML Schema lexical forms for floating-point special values.
///
QString realText(double number)
{
    if (qIsNaN(number))
        return "NaN";
    if (qIsInf(number))
        return number < 0 ? "-INF" : "INF";
    return QString::number(number, 'g', 17);
}

///
/// \brief Emits only values whose declared type has a known UA XML encoding.
///
bool Writer::value(const Node &node)
{
    static const QHash<QString, QString> types{
        {"i=1","Boolean"}, {"i=2","SByte"}, {"i=3","Byte"}, {"i=4","Int16"},
        {"i=5","UInt16"}, {"i=6","Int32"}, {"i=7","UInt32"}, {"i=8","Int64"},
        {"i=9","UInt64"}, {"i=10","Float"}, {"i=11","Double"}, {"i=12","String"},
        {"i=13","DateTime"}, {"i=14","Guid"}, {"i=15","ByteString"}, {"i=17","NodeId"},
        {"i=21","LocalizedText"}, {"i=29","Int32"}, {"i=296","ExtensionObject"},
        {"i=290","Double"}, {"i=294","DateTime"}
    };
    QString type = id(node.dataType);
    for (int i = 0; i < baseTypes.size() && baseTypes.contains(type); ++i)
        type = baseTypes.value(type);
    const QString tag = types.value(type);
    if (tag.isEmpty() || !node.value.isValid())
        return false;
    QVariant data = node.value;
    if (data.canConvert<QOpcUaMultiDimensionalArray>())
        data = data.value<QOpcUaMultiDimensionalArray>().valueArray();
    const bool array = data.typeId() == QMetaType::QVariantList || node.rank > 0;
    const QVariantList items = data.typeId() == QMetaType::QVariantList ? data.toList() : QVariantList{data};
    for (const auto &item : items) {
        if (!item.isValid() || (type == "i=296" && !item.canConvert<QOpcUaArgument>()))
            return false;
    }
    xml.writeStartElement("Value");
    if (array)
        xml.writeStartElement("uax:ListOf" + tag);
    for (const QVariant &item : items) {
        xml.writeStartElement("uax:" + tag);
        if (type == "i=296")
            argument(item.value<QOpcUaArgument>());
        else if (type == "i=10" || type == "i=11")
            xml.writeCharacters(realText(item.toDouble()));
        else if (type == "i=13" || type == "i=294")
            xml.writeCharacters(item.toDateTime().toUTC().toString(Qt::ISODateWithMs));
        else if (type == "i=14")
            xml.writeTextElement("uax:String", item.toUuid().toString(QUuid::WithoutBraces));
        else if (type == "i=15")
            xml.writeCharacters(QString::fromLatin1(item.toByteArray().toBase64()));
        else if (type == "i=17")
            xml.writeTextElement("uax:Identifier", id(item.toString()));
        else if (type == "i=21") {
            const auto text = item.value<QOpcUaLocalizedText>();
            xml.writeTextElement("uax:Locale", text.locale());
            xml.writeTextElement("uax:Text", text.text());
        } else if (type == "i=2" || type == "i=3")
            xml.writeCharacters(QString::number(item.toInt()));
        else
            xml.writeCharacters(item.toString());
        xml.writeEndElement();
    }
    if (array)
        xml.writeEndElement();
    xml.writeEndElement();
    return true;
}

///
/// \brief Preserves enum constants and structure field dependencies.
///
void Writer::definition(const Node &node)
{
    const auto structure = node.definition.value<QOpcUaStructureDefinition>();
    const auto enumeration = node.definition.value<QOpcUaEnumDefinition>();
    if (structure.fields().isEmpty() && enumeration.fields().isEmpty())
        return;
    xml.writeStartElement("Definition");
    xml.writeAttribute("Name", name(node));
    if (structure.structureType() == QOpcUaStructureDefinition::StructureType::Union)
        xml.writeAttribute("IsUnion", "true");
    for (const auto &field : structure.fields()) {
        xml.writeEmptyElement("Field");
        xml.writeAttribute("Name", field.name());
        xml.writeAttribute("DataType", id(field.dataType()));
        xml.writeAttribute("ValueRank", QString::number(field.valueRank()));
        QStringList dimensions;
        for (auto size : field.arrayDimensions())
            dimensions.append(QString::number(size));
        if (!dimensions.isEmpty())
            xml.writeAttribute("ArrayDimensions", dimensions.join(','));
        if (field.isOptional())
            xml.writeAttribute("IsOptional", "true");
    }
    for (const auto &field : enumeration.fields()) {
        xml.writeEmptyElement("Field");
        xml.writeAttribute("Name", field.name());
        xml.writeAttribute("Value", QString::number(field.value()));
    }
    xml.writeEndElement();
}

///
/// \brief Writes common attributes and every incoming hierarchy edge once.
///
void Writer::instance(const Node &node)
{
    static const QHash<Kind, QString> tags{{Kind::Object,"UAObject"}, {Kind::Variable,"UAVariable"},
                                          {Kind::Method,"UAMethod"}, {Kind::DataType,"UADataType"}};
    xml.writeStartElement(tags.value(node.kind));
    xml.writeAttribute("NodeId", id(node.id));
    xml.writeAttribute("BrowseName", name(node));
    if (node.kind != Kind::DataType && !node.parents.isEmpty())
        xml.writeAttribute("ParentNodeId", id(node.parents.first().target));
    if (node.kind == Kind::Variable) {
        xml.writeAttribute("DataType", id(node.dataType));
        xml.writeAttribute("ValueRank", QString::number(node.rank));
        if (!node.dimensions.isEmpty())
            xml.writeAttribute("ArrayDimensions", node.dimensions.join(','));
        xml.writeAttribute("AccessLevel", QString::number(node.access));
    }
    xml.writeTextElement("DisplayName", node.displayName);
    if (!node.description.isEmpty())
        xml.writeTextElement("Description", node.description);
    xml.writeStartElement("References");
    for (const auto &parent : node.parents)
        reference(parent.type, parent.target, true);
    if (node.kind == Kind::Object || node.kind == Kind::Variable) {
        QString type = node.typeDefinition;
        if (type.isEmpty() || QOpcUa::nodeIdEquals(type, "ns=0;i=0"))
            type = node.kind == Kind::Object ? "i=58" : "i=63";
        reference("i=40", type, false);
    }
    xml.writeEndElement();
}

///
/// \brief Resolves namespaces while encoding the body so unused server URIs stay out of the model.
///
QString Writer::write(QIODevice *device, const QStringList &uris, const QList<Node> &nodes, int &omitted)
{
    if (nodes.isEmpty())
        return tr("No application nodes were found.");
    QByteArray body;
    QBuffer buffer(&body);
    buffer.open(QIODevice::WriteOnly);
    xml.setDevice(&buffer);
    xml.setAutoFormatting(true);
    for (const auto &node : nodes) {
        if (node.kind != Kind::DataType)
            continue;
        if (node.parents.isEmpty())
            return tr("Missing base type for %1.").arg(node.id);
        baseTypes.insert(id(node.id), id(node.parents.first().target));
        instance(node);
        definition(node);
        xml.writeEndElement();
    }
    for (const auto &node : nodes) {
        if (node.kind == Kind::DataType)
            continue;
        instance(node);
        if (node.value.isValid() && !value(node))
            ++omitted;
        xml.writeEndElement();
    }
    if (invalid || xml.hasError() || namespaces.size() == 1)
        return tr("Invalid node identifier or XML content.");
    QXmlStreamWriter header(device);
    header.setAutoFormatting(true);
    header.writeStartDocument();
    header.writeStartElement("UANodeSet");
    header.writeDefaultNamespace("http://opcfoundation.org/UA/2011/03/UANodeSet.xsd");
    header.writeNamespace("http://opcfoundation.org/UA/2008/02/Types.xsd", "uax");
    header.writeStartElement("NamespaceUris");
    for (int ns : namespaces.mid(1)) {
        if (uris.value(ns).isEmpty())
            return tr("Missing namespace URI for index %1.").arg(ns);
        header.writeTextElement("Uri", uris.at(ns));
    }
    header.writeEndElement();
    header.writeStartElement("Models");
    for (int ns : namespaces.mid(1)) {
        header.writeEmptyElement("Model");
        header.writeAttribute("ModelUri", uris.at(ns));
    }
    header.writeEndElement();
    if (device->write(body) != body.size())
        return device->errorString();
    header.writeEndDocument();
    return header.hasError() ? tr("Could not write XML.") : QString();
}

}

///
/// \brief Writes a self-contained NodeSet2 snapshot, leaving the destination intact on failure.
/// \param omitted Number of values without a supported XML representation.
/// \return Error message, empty on success.
///
QString save(const QString &path, const QStringList &uris, const QList<Node> &nodes, int &omitted)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return file.errorString();
    const QString error = Writer().write(&file, uris, nodes, omitted);
    if (!error.isEmpty())
        return error;
    return file.commit() ? QString() : file.errorString();
}

}
