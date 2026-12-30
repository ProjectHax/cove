#pragma once

#include <QByteArray>
#include <QMetaType>
#include <QString>
#include <QVector>

namespace cove {

enum class S3Permission {
    FullControl,
    Read,
    Write,
    ReadAcp,
    WriteAcp
};

enum class S3GranteeType {
    CanonicalUser,
    Group,
    Email
};

enum class S3Group {
    None,
    AllUsers,
    AuthenticatedUsers
};

enum class S3CannedAcl {
    Private,
    PublicRead,
    PublicReadWrite,
    AuthenticatedRead,
    BucketOwnerRead,
    BucketOwnerFullControl
};

struct S3Grantee {
    S3GranteeType type = S3GranteeType::CanonicalUser;
    QString id;
    QString displayName;
    S3Group group = S3Group::None;

    bool operator==(const S3Grantee& other) const {
        return type == other.type && id == other.id && group == other.group;
    }
    bool operator!=(const S3Grantee& other) const { return !(*this == other); }
};

struct S3Grant {
    S3Grantee grantee;
    S3Permission permission = S3Permission::Read;

    bool operator==(const S3Grant& other) const {
        return grantee == other.grantee && permission == other.permission;
    }
    bool operator!=(const S3Grant& other) const { return !(*this == other); }
};

struct S3Acl {
    S3Grantee owner;
    QVector<S3Grant> grants;

    bool operator==(const S3Acl& other) const {
        return owner == other.owner && grants == other.grants;
    }
    bool operator!=(const S3Acl& other) const { return !(*this == other); }
};

// String conversions
QString s3PermissionToString(S3Permission perm);
S3Permission s3PermissionFromString(const QString& str);
QString s3PermissionDisplayString(S3Permission perm);

QString s3GroupUri(S3Group group);
S3Group s3GroupFromUri(const QString& uri);
QString s3GroupDisplayString(S3Group group);

QString s3GranteeDisplayString(const S3Grantee& grantee);

QString s3CannedAclToString(S3CannedAcl acl);
QString s3CannedAclDisplayString(S3CannedAcl acl);

// XML parsing and serialization
S3Acl parseS3AclResponse(const QByteArray& xml);
QByteArray serializeS3Acl(const S3Acl& acl);

} // namespace cove

Q_DECLARE_METATYPE(cove::S3Grantee)
