#include "S3Acl.hpp"
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace cove {

namespace {

constexpr QLatin1StringView kAllUsersUri("http://acs.amazonaws.com/groups/global/AllUsers");
constexpr QLatin1StringView kAuthenticatedUsersUri("http://acs.amazonaws.com/groups/global/AuthenticatedUsers");

} // namespace

// --- String conversions ---

QString s3PermissionToString(S3Permission perm) {
    switch (perm) {
        case S3Permission::FullControl: return QStringLiteral("FULL_CONTROL");
        case S3Permission::Read: return QStringLiteral("READ");
        case S3Permission::Write: return QStringLiteral("WRITE");
        case S3Permission::ReadAcp: return QStringLiteral("READ_ACP");
        case S3Permission::WriteAcp: return QStringLiteral("WRITE_ACP");
    }
    return QStringLiteral("READ");
}

S3Permission s3PermissionFromString(const QString& str) {
    if (str == QLatin1String("FULL_CONTROL")) return S3Permission::FullControl;
    if (str == QLatin1String("WRITE")) return S3Permission::Write;
    if (str == QLatin1String("READ_ACP")) return S3Permission::ReadAcp;
    if (str == QLatin1String("WRITE_ACP")) return S3Permission::WriteAcp;
    return S3Permission::Read;
}

QString s3PermissionDisplayString(S3Permission perm) {
    switch (perm) {
        case S3Permission::FullControl: return QStringLiteral("Full Control");
        case S3Permission::Read: return QStringLiteral("Read");
        case S3Permission::Write: return QStringLiteral("Write");
        case S3Permission::ReadAcp: return QStringLiteral("Read ACP");
        case S3Permission::WriteAcp: return QStringLiteral("Write ACP");
    }
    return QStringLiteral("Read");
}

QString s3GroupUri(S3Group group) {
    switch (group) {
        case S3Group::None: return {};
        case S3Group::AllUsers: return QString(kAllUsersUri);
        case S3Group::AuthenticatedUsers: return QString(kAuthenticatedUsersUri);
    }
    return {};
}

S3Group s3GroupFromUri(const QString& uri) {
    if (uri == kAllUsersUri) return S3Group::AllUsers;
    if (uri == kAuthenticatedUsersUri) return S3Group::AuthenticatedUsers;
    return S3Group::None;
}

QString s3GroupDisplayString(S3Group group) {
    switch (group) {
        case S3Group::None: return {};
        case S3Group::AllUsers: return QStringLiteral("Everyone (AllUsers)");
        case S3Group::AuthenticatedUsers: return QStringLiteral("Authenticated Users");
    }
    return {};
}

QString s3GranteeDisplayString(const S3Grantee& grantee) {
    if (grantee.type == S3GranteeType::Group) {
        QString label = s3GroupDisplayString(grantee.group);
        return label.isEmpty() ? grantee.id : label;
    }
    if (grantee.type == S3GranteeType::Email) {
        return grantee.id;
    }
    if (!grantee.displayName.isEmpty()) {
        return grantee.displayName;
    }
    return grantee.id;
}

QString s3CannedAclToString(S3CannedAcl acl) {
    switch (acl) {
        case S3CannedAcl::Private: return QStringLiteral("private");
        case S3CannedAcl::PublicRead: return QStringLiteral("public-read");
        case S3CannedAcl::PublicReadWrite: return QStringLiteral("public-read-write");
        case S3CannedAcl::AuthenticatedRead: return QStringLiteral("authenticated-read");
        case S3CannedAcl::BucketOwnerRead: return QStringLiteral("bucket-owner-read");
        case S3CannedAcl::BucketOwnerFullControl: return QStringLiteral("bucket-owner-full-control");
    }
    return QStringLiteral("private");
}

QString s3CannedAclDisplayString(S3CannedAcl acl) {
    switch (acl) {
        case S3CannedAcl::Private: return QStringLiteral("Private");
        case S3CannedAcl::PublicRead: return QStringLiteral("Public Read");
        case S3CannedAcl::PublicReadWrite: return QStringLiteral("Public Read/Write");
        case S3CannedAcl::AuthenticatedRead: return QStringLiteral("Authenticated Read");
        case S3CannedAcl::BucketOwnerRead: return QStringLiteral("Bucket Owner Read");
        case S3CannedAcl::BucketOwnerFullControl: return QStringLiteral("Bucket Owner Full Control");
    }
    return QStringLiteral("Private");
}

// --- XML parsing ---

S3Acl parseS3AclResponse(const QByteArray& xml) {
    S3Acl acl;
    QXmlStreamReader reader(xml);

    while (!reader.atEnd() && !reader.hasError()) {
        reader.readNext();

        if (reader.tokenType() == QXmlStreamReader::StartElement) {
            if (reader.name() == QStringLiteral("Owner")) {
                while (!reader.atEnd() && !reader.hasError() &&
                       !(reader.tokenType() == QXmlStreamReader::EndElement &&
                         reader.name() == QStringLiteral("Owner"))) {
                    reader.readNext();
                    if (reader.tokenType() == QXmlStreamReader::StartElement) {
                        if (reader.name() == QStringLiteral("ID")) {
                            acl.owner.id = reader.readElementText(QXmlStreamReader::SkipChildElements);
                        } else if (reader.name() == QStringLiteral("DisplayName")) {
                            acl.owner.displayName = reader.readElementText(QXmlStreamReader::SkipChildElements);
                        }
                    }
                }
                acl.owner.type = S3GranteeType::CanonicalUser;
            } else if (reader.name() == QStringLiteral("Grant")) {
                S3Grant grant;
                while (!reader.atEnd() && !reader.hasError() &&
                       !(reader.tokenType() == QXmlStreamReader::EndElement &&
                         reader.name() == QStringLiteral("Grant"))) {
                    reader.readNext();
                    if (reader.tokenType() == QXmlStreamReader::StartElement) {
                        if (reader.name() == QStringLiteral("Grantee")) {
                            QString xsiType = reader.attributes().value(
                                QStringLiteral("http://www.w3.org/2001/XMLSchema-instance"),
                                QStringLiteral("type")).toString();

                            if (xsiType == QLatin1String("Group")) {
                                grant.grantee.type = S3GranteeType::Group;
                            } else if (xsiType == QLatin1String("AmazonCustomerByEmail")) {
                                grant.grantee.type = S3GranteeType::Email;
                            } else {
                                grant.grantee.type = S3GranteeType::CanonicalUser;
                            }

                            while (!reader.atEnd() && !reader.hasError() &&
                                   !(reader.tokenType() == QXmlStreamReader::EndElement &&
                                     reader.name() == QStringLiteral("Grantee"))) {
                                reader.readNext();
                                if (reader.tokenType() == QXmlStreamReader::StartElement) {
                                    if (reader.name() == QStringLiteral("ID")) {
                                        grant.grantee.id = reader.readElementText(QXmlStreamReader::SkipChildElements);
                                    } else if (reader.name() == QStringLiteral("DisplayName")) {
                                        grant.grantee.displayName = reader.readElementText(QXmlStreamReader::SkipChildElements);
                                    } else if (reader.name() == QStringLiteral("EmailAddress")) {
                                        grant.grantee.type = S3GranteeType::Email;
                                        grant.grantee.id = reader.readElementText(QXmlStreamReader::SkipChildElements);
                                    } else if (reader.name() == QStringLiteral("URI")) {
                                        QString uri = reader.readElementText(QXmlStreamReader::SkipChildElements);
                                        grant.grantee.id = uri;
                                        grant.grantee.group = s3GroupFromUri(uri);
                                    }
                                }
                            }
                        } else if (reader.name() == QStringLiteral("Permission")) {
                            grant.permission = s3PermissionFromString(
                                reader.readElementText(QXmlStreamReader::SkipChildElements));
                        }
                    }
                }
                if (!reader.hasError()) {
                    acl.grants.append(grant);
                }
            }
        }
    }

    return acl;
}

// --- XML serialization ---

QByteArray serializeS3Acl(const S3Acl& acl) {
    QByteArray data;
    QXmlStreamWriter writer(&data);
    writer.writeStartDocument();
    writer.writeStartElement(QStringLiteral("AccessControlPolicy"));
    writer.writeDefaultNamespace(QStringLiteral("http://s3.amazonaws.com/doc/2006-03-01/"));

    // Owner
    writer.writeStartElement(QStringLiteral("Owner"));
    writer.writeTextElement(QStringLiteral("ID"), acl.owner.id);
    if (!acl.owner.displayName.isEmpty()) {
        writer.writeTextElement(QStringLiteral("DisplayName"), acl.owner.displayName);
    }
    writer.writeEndElement(); // Owner

    // AccessControlList
    writer.writeStartElement(QStringLiteral("AccessControlList"));
    for (const S3Grant& grant : acl.grants) {
        writer.writeStartElement(QStringLiteral("Grant"));

        // Grantee
        writer.writeStartElement(QStringLiteral("Grantee"));
        writer.writeAttribute(QStringLiteral("xmlns:xsi"),
                              QStringLiteral("http://www.w3.org/2001/XMLSchema-instance"));
        if (grant.grantee.type == S3GranteeType::Group) {
            writer.writeAttribute(QStringLiteral("xsi:type"), QStringLiteral("Group"));
            const QString uri = (grant.grantee.group != S3Group::None)
                ? s3GroupUri(grant.grantee.group)
                : grant.grantee.id;
            writer.writeTextElement(QStringLiteral("URI"), uri);
        } else if (grant.grantee.type == S3GranteeType::Email) {
            writer.writeAttribute(QStringLiteral("xsi:type"), QStringLiteral("AmazonCustomerByEmail"));
            writer.writeTextElement(QStringLiteral("EmailAddress"), grant.grantee.id);
        } else {
            writer.writeAttribute(QStringLiteral("xsi:type"), QStringLiteral("CanonicalUser"));
            writer.writeTextElement(QStringLiteral("ID"), grant.grantee.id);
            if (!grant.grantee.displayName.isEmpty()) {
                writer.writeTextElement(QStringLiteral("DisplayName"), grant.grantee.displayName);
            }
        }
        writer.writeEndElement(); // Grantee

        // Permission
        writer.writeTextElement(QStringLiteral("Permission"), s3PermissionToString(grant.permission));
        writer.writeEndElement(); // Grant
    }
    writer.writeEndElement(); // AccessControlList

    writer.writeEndElement(); // AccessControlPolicy
    writer.writeEndDocument();

    return data;
}

} // namespace cove
