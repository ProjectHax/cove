#pragma once

#include <QString>
#include <QStringList>
#include <vector>

namespace cove {

enum class S3Provider {
    AWS,
    CloudflareR2,
    BackblazeB2,
    Wasabi,
    DigitalOceanSpaces,
    Linode,
    Vultr,
    Hetzner,
    Scaleway,
    OVHcloud,
    GoogleCloud,
    IBMCloud,
    OracleCloud,
    Tigris,
    Storj,
    DreamHost,
    MinIO,
    Custom
};

struct S3ProviderInfo {
    S3Provider provider;
    QString displayName;
    QString endpointPattern;       // {region} placeholder, fixed host, or empty if user supplies host
    QString endpointPlaceholder;   // Shown when endpoint is empty/editable
    bool regionInEndpoint = false;
    bool endpointEditable = false; // True when user must supply account/namespace/custom host
    int defaultPort = 443;
    QString defaultRegion;
    QString regionPlaceholder;
    QStringList commonRegions;
};

inline std::vector<S3ProviderInfo> s3Providers() {
    return {
        { S3Provider::AWS,
          QStringLiteral("Amazon S3 (AWS)"),
          QStringLiteral("s3.{region}.amazonaws.com"),
          QStringLiteral("s3.us-east-1.amazonaws.com"),
          true, false, 443,
          QStringLiteral("us-east-1"),
          QStringLiteral("us-east-1"),
          { QStringLiteral("us-east-1"), QStringLiteral("us-east-2"),
            QStringLiteral("us-west-1"), QStringLiteral("us-west-2"),
            QStringLiteral("eu-west-1"), QStringLiteral("eu-west-2"),
            QStringLiteral("eu-west-3"), QStringLiteral("eu-central-1"),
            QStringLiteral("eu-central-2"), QStringLiteral("eu-north-1"),
            QStringLiteral("ap-south-1"), QStringLiteral("ap-northeast-1"),
            QStringLiteral("ap-northeast-2"), QStringLiteral("ap-southeast-1"),
            QStringLiteral("ap-southeast-2"), QStringLiteral("ca-central-1"),
            QStringLiteral("sa-east-1"), QStringLiteral("me-central-1"),
            QStringLiteral("af-south-1") } },

        { S3Provider::CloudflareR2,
          QStringLiteral("Cloudflare R2"),
          QString(),
          QStringLiteral("<account-id>.r2.cloudflarestorage.com"),
          false, true, 443,
          QStringLiteral("auto"),
          QStringLiteral("auto"),
          { QStringLiteral("auto"), QStringLiteral("wnam"),
            QStringLiteral("enam"), QStringLiteral("weur"),
            QStringLiteral("eeur"), QStringLiteral("apac") } },

        { S3Provider::BackblazeB2,
          QStringLiteral("Backblaze B2"),
          QStringLiteral("s3.{region}.backblazeb2.com"),
          QStringLiteral("s3.us-west-004.backblazeb2.com"),
          true, false, 443,
          QStringLiteral("us-west-004"),
          QStringLiteral("us-west-004"),
          { QStringLiteral("us-west-004"), QStringLiteral("us-west-002"),
            QStringLiteral("us-west-001"), QStringLiteral("us-east-005"),
            QStringLiteral("eu-central-003"), QStringLiteral("ca-east-006") } },

        { S3Provider::Wasabi,
          QStringLiteral("Wasabi"),
          QStringLiteral("s3.{region}.wasabisys.com"),
          QStringLiteral("s3.us-east-1.wasabisys.com"),
          true, false, 443,
          QStringLiteral("us-east-1"),
          QStringLiteral("us-east-1"),
          { QStringLiteral("us-east-1"), QStringLiteral("us-east-2"),
            QStringLiteral("us-central-1"), QStringLiteral("us-west-1"),
            QStringLiteral("eu-central-1"), QStringLiteral("eu-central-2"),
            QStringLiteral("eu-west-1"), QStringLiteral("eu-west-2"),
            QStringLiteral("ap-northeast-1"), QStringLiteral("ap-northeast-2"),
            QStringLiteral("ap-southeast-1"), QStringLiteral("ap-southeast-2"),
            QStringLiteral("ca-central-1") } },

        { S3Provider::DigitalOceanSpaces,
          QStringLiteral("DigitalOcean Spaces"),
          QStringLiteral("{region}.digitaloceanspaces.com"),
          QStringLiteral("nyc3.digitaloceanspaces.com"),
          true, false, 443,
          QStringLiteral("nyc3"),
          QStringLiteral("nyc3"),
          { QStringLiteral("nyc3"), QStringLiteral("sfo3"),
            QStringLiteral("sfo2"), QStringLiteral("ams3"),
            QStringLiteral("sgp1"), QStringLiteral("fra1"),
            QStringLiteral("blr1"), QStringLiteral("syd1"),
            QStringLiteral("lon1"), QStringLiteral("tor1"),
            QStringLiteral("atl1") } },

        { S3Provider::Linode,
          QStringLiteral("Linode / Akamai Object Storage"),
          QStringLiteral("{region}.linodeobjects.com"),
          QStringLiteral("us-east-1.linodeobjects.com"),
          true, false, 443,
          QStringLiteral("us-east-1"),
          QStringLiteral("us-east-1"),
          { QStringLiteral("us-east-1"), QStringLiteral("us-southeast-1"),
            QStringLiteral("us-iad-1"), QStringLiteral("us-ord-1"),
            QStringLiteral("us-lax-1"), QStringLiteral("us-sea-1"),
            QStringLiteral("eu-central-1"), QStringLiteral("fr-par-1"),
            QStringLiteral("nl-ams-1"), QStringLiteral("gb-lon-1"),
            QStringLiteral("se-sto-1"), QStringLiteral("ap-south-1"),
            QStringLiteral("jp-osa-1"), QStringLiteral("in-maa-1"),
            QStringLiteral("id-cgk-1"), QStringLiteral("br-gru-1"),
            QStringLiteral("au-mel-1") } },

        { S3Provider::Vultr,
          QStringLiteral("Vultr Object Storage"),
          QStringLiteral("{region}.vultrobjects.com"),
          QStringLiteral("ewr1.vultrobjects.com"),
          true, false, 443,
          QStringLiteral("ewr1"),
          QStringLiteral("ewr1"),
          { QStringLiteral("ewr1"), QStringLiteral("sjc1"),
            QStringLiteral("ams1"), QStringLiteral("sgp1"),
            QStringLiteral("blr1"), QStringLiteral("del1") } },

        { S3Provider::Hetzner,
          QStringLiteral("Hetzner Object Storage"),
          QStringLiteral("{region}.your-objectstorage.com"),
          QStringLiteral("fsn1.your-objectstorage.com"),
          true, false, 443,
          QStringLiteral("fsn1"),
          QStringLiteral("fsn1"),
          { QStringLiteral("fsn1"), QStringLiteral("nbg1"),
            QStringLiteral("hel1") } },

        { S3Provider::Scaleway,
          QStringLiteral("Scaleway Object Storage"),
          QStringLiteral("s3.{region}.scw.cloud"),
          QStringLiteral("s3.fr-par.scw.cloud"),
          true, false, 443,
          QStringLiteral("fr-par"),
          QStringLiteral("fr-par"),
          { QStringLiteral("fr-par"), QStringLiteral("nl-ams"),
            QStringLiteral("pl-waw") } },

        { S3Provider::OVHcloud,
          QStringLiteral("OVHcloud Object Storage"),
          QStringLiteral("s3.{region}.io.cloud.ovh.net"),
          QStringLiteral("s3.gra.io.cloud.ovh.net"),
          true, false, 443,
          QStringLiteral("gra"),
          QStringLiteral("gra"),
          { QStringLiteral("gra"), QStringLiteral("sbg"),
            QStringLiteral("rbx"), QStringLiteral("bhs"),
            QStringLiteral("de"), QStringLiteral("uk"),
            QStringLiteral("waw"), QStringLiteral("sgp"),
            QStringLiteral("syd"), QStringLiteral("us-east-va"),
            QStringLiteral("us-west-or") } },

        { S3Provider::GoogleCloud,
          QStringLiteral("Google Cloud Storage (S3)"),
          QStringLiteral("storage.googleapis.com"),
          QStringLiteral("storage.googleapis.com"),
          false, false, 443,
          QStringLiteral("auto"),
          QStringLiteral("auto"),
          { QStringLiteral("auto"), QStringLiteral("us-central1"),
            QStringLiteral("us-east1"), QStringLiteral("us-west1"),
            QStringLiteral("europe-west1"), QStringLiteral("europe-west4"),
            QStringLiteral("asia-east1") } },

        { S3Provider::IBMCloud,
          QStringLiteral("IBM Cloud Object Storage"),
          QStringLiteral("s3.{region}.cloud-object-storage.appdomain.cloud"),
          QStringLiteral("s3.us-south.cloud-object-storage.appdomain.cloud"),
          true, false, 443,
          QStringLiteral("us-south"),
          QStringLiteral("us-south"),
          { QStringLiteral("us-south"), QStringLiteral("us-east"),
            QStringLiteral("eu-gb"), QStringLiteral("eu-de"),
            QStringLiteral("jp-tok"), QStringLiteral("au-syd"),
            QStringLiteral("ca-tor"), QStringLiteral("br-sao") } },

        { S3Provider::OracleCloud,
          QStringLiteral("Oracle Cloud (OCI S3)"),
          QString(),
          QStringLiteral("<namespace>.compat.objectstorage.us-ashburn-1.oraclecloud.com"),
          false, true, 443,
          QStringLiteral("us-ashburn-1"),
          QStringLiteral("us-ashburn-1"),
          { QStringLiteral("us-ashburn-1"), QStringLiteral("us-phoenix-1"),
            QStringLiteral("eu-frankfurt-1"), QStringLiteral("uk-london-1"),
            QStringLiteral("ap-tokyo-1"), QStringLiteral("ap-sydney-1") } },

        { S3Provider::Tigris,
          QStringLiteral("Tigris Data"),
          QStringLiteral("fly.storage.tigris.dev"),
          QStringLiteral("fly.storage.tigris.dev"),
          false, false, 443,
          QStringLiteral("auto"),
          QStringLiteral("auto"),
          { QStringLiteral("auto") } },

        { S3Provider::Storj,
          QStringLiteral("Storj DCS"),
          QStringLiteral("gateway.storjshare.io"),
          QStringLiteral("gateway.storjshare.io"),
          false, false, 443,
          QStringLiteral("us1"),
          QStringLiteral("us1"),
          { QStringLiteral("us1"), QStringLiteral("eu1"),
            QStringLiteral("ap1") } },

        { S3Provider::DreamHost,
          QStringLiteral("DreamHost DreamObjects"),
          QStringLiteral("objects-us-east-1.dream.io"),
          QStringLiteral("objects-us-east-1.dream.io"),
          false, false, 443,
          QStringLiteral("us-east-1"),
          QStringLiteral("us-east-1"),
          { QStringLiteral("us-east-1") } },

        { S3Provider::MinIO,
          QStringLiteral("MinIO / Local S3"),
          QStringLiteral("localhost"),
          QStringLiteral("localhost"),
          false, true, 9000,
          QStringLiteral("us-east-1"),
          QStringLiteral("us-east-1"),
          { QStringLiteral("us-east-1") } },

        { S3Provider::Custom,
          QStringLiteral("Custom S3-Compatible"),
          QString(),
          QStringLiteral("s3.example.com"),
          false, true, 443,
          QStringLiteral("us-east-1"),
          QStringLiteral("us-east-1"),
          { QStringLiteral("us-east-1"), QStringLiteral("auto") } },
    };
}

inline QString buildS3Endpoint(const S3ProviderInfo& info, const QString& region) {
    if (info.endpointPattern.isEmpty()) {
        return {};
    }
    QString endpoint = info.endpointPattern;
    QString regionValue = region.isEmpty() ? info.defaultRegion : region;
    endpoint.replace(QStringLiteral("{region}"), regionValue);
    return endpoint;
}

inline S3Provider detectS3Provider(const QString& host) {
    QString normalized = host.trimmed().toLower();
    if (normalized.startsWith(QStringLiteral("https://"))) {
        normalized = normalized.mid(8);
    } else if (normalized.startsWith(QStringLiteral("http://"))) {
        normalized = normalized.mid(7);
    }
    const qsizetype slashPos = normalized.indexOf(QLatin1Char('/'));
    if (slashPos >= 0) {
        normalized = normalized.left(slashPos);
    }
    if (!normalized.startsWith(QLatin1Char('['))) {
        const qsizetype colonPos = normalized.lastIndexOf(QLatin1Char(':'));
        if (colonPos >= 0) {
            normalized = normalized.left(colonPos);
        }
    }

    if (normalized.isEmpty() || normalized.endsWith(QStringLiteral(".amazonaws.com"))) {
        return S3Provider::AWS;
    }
    if (normalized.endsWith(QStringLiteral(".r2.cloudflarestorage.com"))) {
        return S3Provider::CloudflareR2;
    }
    if (normalized.endsWith(QStringLiteral(".backblazeb2.com"))) {
        return S3Provider::BackblazeB2;
    }
    if (normalized.endsWith(QStringLiteral(".wasabisys.com"))) {
        return S3Provider::Wasabi;
    }
    if (normalized.endsWith(QStringLiteral(".digitaloceanspaces.com"))) {
        return S3Provider::DigitalOceanSpaces;
    }
    if (normalized.endsWith(QStringLiteral(".linodeobjects.com"))) {
        return S3Provider::Linode;
    }
    if (normalized.endsWith(QStringLiteral(".vultrobjects.com"))) {
        return S3Provider::Vultr;
    }
    if (normalized.endsWith(QStringLiteral(".your-objectstorage.com"))) {
        return S3Provider::Hetzner;
    }
    if (normalized.endsWith(QStringLiteral(".scw.cloud"))) {
        return S3Provider::Scaleway;
    }
    if (normalized.endsWith(QStringLiteral(".cloud.ovh.net"))) {
        return S3Provider::OVHcloud;
    }
    if (normalized == QStringLiteral("storage.googleapis.com")) {
        return S3Provider::GoogleCloud;
    }
    if (normalized.endsWith(QStringLiteral(".cloud-object-storage.appdomain.cloud"))) {
        return S3Provider::IBMCloud;
    }
    if (normalized.contains(QStringLiteral(".compat.objectstorage.")) &&
        normalized.endsWith(QStringLiteral(".oraclecloud.com"))) {
        return S3Provider::OracleCloud;
    }
    if (normalized.endsWith(QStringLiteral(".tigris.dev"))) {
        return S3Provider::Tigris;
    }
    if (normalized.endsWith(QStringLiteral(".storjshare.io"))) {
        return S3Provider::Storj;
    }
    if (normalized.endsWith(QStringLiteral(".dream.io"))) {
        return S3Provider::DreamHost;
    }
    return S3Provider::Custom;
}

} // namespace cove
