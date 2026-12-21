#!/usr/bin/env python3
"""Minimal OPC UA server used by the integration tests.

Exposes, under the standard Objects folder, everything the integration tests
need to drive the live client paths, and prints machine-readable lines once it
is listening:

    ENDPOINT opc.tcp://127.0.0.1:<port>/ouaexp/
    NODE     ns=<idx>;s=the.answer      (writable Double = 42, stable, with an
                                         ImagePNG Icon property)
    COUNTER  ns=<idx>;s=counter         (Double, changes over time)
    QUALIFIED ns=<idx>;s=qualified.name (QualifiedName, stable)
    RANGE    ns=<idx>;s=range           (Range structure, stable)
    METHOD   ns=<idx>;s=multiply        (Double,Double -> Double)
    OBJECTS  ns=0;i=85                   (owner object for the method)
    SERVER_CERT <path>                   (only with --certificate-auth)
    READY

By default the server is anonymous and unsecured. Two authentication modes can
be requested instead:

    --user NAME --password SECRET
        Advertises only the username token on the unsecured endpoint and
        accepts exactly that credential pair.

    --certificate-auth [--client-certificate DER]...
        Generates a self-signed server key pair, advertises a
        Basic256Sha256/SignAndEncrypt endpoint carrying only the X509 token,
        and accepts exactly the listed client certificates. Passing none makes
        every client certificate untrusted, which is how the tests drive the
        rejection path. With --expired-certificate the server certificate is
        already expired, which is how the tests drive the client path where a
        certificate fails validation on its dates rather than on trust.

The C++ tests launch this with QProcess, wait for READY, drive the client, then
kill the process. Requires the 'asyncua' package (pip install asyncua); if it is
missing the script prints NO_ASYNCUA and the tests skip themselves.
"""

import argparse
import asyncio
import struct
import sys
import tempfile
import time
import zlib
from pathlib import Path


def single_pixel_png() -> bytes:
    """Encodes one opaque grey pixel as PNG, without an imaging library."""
    def chunk(kind: bytes, data: bytes) -> bytes:
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    header = struct.pack(">IIBBBBB", 1, 1, 8, 6, 0, 0, 0)
    pixels = zlib.compress(b"\x00\x80\x80\x80\xff")
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", pixels) + chunk(b"IEND", b"")


def build_user_manager(users, expected_user, expected_password, trusted_certificates):
    """Returns a user manager accepting one credential pair and a certificate allow-list."""

    class TestUserManager:
        def get_user(self, iserver, username=None, password=None, certificate=None):
            # A username token carries no certificate of its own; asyncua then passes the
            # secure-channel peer certificate here, which is empty on an open channel.
            if username is not None:
                if expected_user is None or username != expected_user:
                    return None
                if password != expected_password:
                    return None
                return users.User(role=users.UserRole.Admin)
            if certificate and certificate in trusted_certificates:
                return users.User(role=users.UserRole.User)
            return None

    return TestUserManager()


def create_server_certificate(certificate_dir, application_uri):
    """Generates a self-signed server key pair and returns the (certificate, key) paths."""
    from asyncua.crypto.cert_gen import setup_self_signed_certificate
    from cryptography.x509.oid import ExtendedKeyUsageOID

    certificate_file = certificate_dir / "server_cert.der"
    key_file = certificate_dir / "server_key.pem"
    asyncio.run(
        setup_self_signed_certificate(
            key_file,
            certificate_file,
            application_uri,
            "127.0.0.1",
            [ExtendedKeyUsageOID.CLIENT_AUTH, ExtendedKeyUsageOID.SERVER_AUTH],
            {"countryName": "XX", "organizationName": "OuaExp Tests", "commonName": "OuaExp Test Server"},
        )
    )
    return certificate_file, key_file


def create_expired_server_certificate(certificate_dir, application_uri):
    """Generates an already expired self-signed server key pair, as asyncua only issues valid ones.

    Drives the client path where the server certificate fails validation on its validity
    period rather than on trust, which a client must still be able to offer as a trust
    decision instead of a hard failure.
    """
    import datetime

    from cryptography import x509
    from cryptography.hazmat.primitives import hashes, serialization
    from cryptography.hazmat.primitives.asymmetric import rsa
    from cryptography.x509.oid import ExtendedKeyUsageOID, NameOID

    certificate_file = certificate_dir / "server_cert.der"
    key_file = certificate_dir / "server_key.pem"

    key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
    now = datetime.datetime.now(datetime.timezone.utc)
    subject = x509.Name([
        x509.NameAttribute(NameOID.COMMON_NAME, "OuaExp Expired Test Server"),
        x509.NameAttribute(NameOID.ORGANIZATION_NAME, "OuaExp Tests"),
        x509.NameAttribute(NameOID.COUNTRY_NAME, "XX"),
    ])
    certificate = (
        x509.CertificateBuilder()
        .subject_name(subject)
        .issuer_name(subject)
        .public_key(key.public_key())
        .serial_number(x509.random_serial_number())
        .not_valid_before(now - datetime.timedelta(days=60))
        .not_valid_after(now - datetime.timedelta(days=1))
        .add_extension(x509.SubjectAlternativeName([
            x509.UniformResourceIdentifier(application_uri),
            x509.DNSName("127.0.0.1"),
        ]), critical=False)
        .add_extension(x509.BasicConstraints(ca=False, path_length=None), critical=True)
        .add_extension(x509.KeyUsage(
            digital_signature=True,
            content_commitment=True,
            key_encipherment=True,
            data_encipherment=True,
            key_agreement=False,
            key_cert_sign=False,
            crl_sign=False,
            encipher_only=False,
            decipher_only=False,
        ), critical=True)
        .add_extension(x509.ExtendedKeyUsage([
            ExtendedKeyUsageOID.CLIENT_AUTH,
            ExtendedKeyUsageOID.SERVER_AUTH,
        ]), critical=False)
        .sign(private_key=key, algorithm=hashes.SHA256())
    )

    key_file.write_bytes(key.private_bytes(
        encoding=serialization.Encoding.PEM,
        format=serialization.PrivateFormat.PKCS8,
        encryption_algorithm=serialization.NoEncryption(),
    ))
    certificate_file.write_bytes(certificate.public_bytes(encoding=serialization.Encoding.DER))
    return certificate_file, key_file


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=48401)
    parser.add_argument("--browse-overload", action="store_true")
    parser.add_argument("--user", help="Enable username authentication for this user name.")
    parser.add_argument("--password", default="", help="Password expected together with --user.")
    parser.add_argument("--certificate-auth", action="store_true",
                        help="Enable a secured endpoint carrying the X509 user token.")
    parser.add_argument("--client-certificate", action="append", default=[], metavar="DER",
                        help="Trust this DER client certificate for X509 authentication.")
    parser.add_argument("--expired-certificate", action="store_true",
                        help="Secure the server with an already expired certificate.")
    args = parser.parse_args()

    try:
        from asyncua.sync import Server
        from asyncua import ua
        from asyncua.common.methods import uamethod
        from asyncua.server import user_managers as users
    except Exception as exc:  # pragma: no cover - exercised only when asyncua is absent
        print(f"NO_ASYNCUA {exc}", flush=True)
        return 1

    endpoint = f"opc.tcp://127.0.0.1:{args.port}/ouaexp/"
    server = Server()
    server.set_endpoint(endpoint)
    server.set_server_name("OuaExp Test Server")

    certificate_directory = None
    server_certificate = None
    if args.certificate_auth:
        certificate_directory = tempfile.TemporaryDirectory(prefix="ouaexp-server-pki-")
        create_certificate = (create_expired_server_certificate if args.expired_certificate
                              else create_server_certificate)
        server_certificate, server_key = create_certificate(
            Path(certificate_directory.name), server.aio_obj.get_application_uri())
        server.load_certificate(str(server_certificate))
        server.load_private_key(str(server_key))
        server.set_security_policy([ua.SecurityPolicyType.NoSecurity,
                                    ua.SecurityPolicyType.Basic256Sha256_SignAndEncrypt])
        server.set_identity_tokens([ua.X509IdentityToken])
    elif args.user:
        server.set_identity_tokens([ua.UserNameIdentityToken])

    if args.certificate_auth or args.user:
        trusted = {Path(path).read_bytes() for path in args.client_certificate}
        server.aio_obj.iserver.set_user_manager(
            build_user_manager(users, args.user, args.password, trusted))

    idx = server.register_namespace("http://ouaexp.tests")
    objects = server.nodes.objects

    answer = objects.add_variable(
        ua.NodeId("the.answer", idx),
        ua.QualifiedName("TheAnswer", idx),
        42.0,
        ua.VariantType.Double,
    )
    answer.set_writable()
    if args.browse_overload:
        from asyncua.common.utils import ServiceError

        view = server.aio_obj.iserver.view_service
        browse = view.browse
        failures = 2

        def overloaded_browse(params):
            nonlocal failures
            for desc in params.NodesToBrowse:
                if desc.NodeId == ua.NodeId("the.answer.busy", idx):
                    raise ServiceError(ua.StatusCodes.BadTooManyOperations)
                if failures and desc.NodeId == ua.NodeId("the.answer.Icon", idx):
                    failures -= 1
                    raise ServiceError(ua.StatusCodes.BadTooManyOperations)
            return browse(params)

        view.browse = overloaded_browse
    answer.add_property(
        ua.NodeId("the.answer.Icon", idx),
        ua.QualifiedName("Icon", 0),
        ua.Variant(single_pixel_png(), ua.VariantType.ByteString),
        datatype=ua.NodeId(ua.ObjectIds.ImagePNG),
    )

    counter = objects.add_variable(
        ua.NodeId("counter", idx),
        ua.QualifiedName("Counter", idx),
        0.0,
        ua.VariantType.Double,
    )
    counter.set_writable()

    # Values of the types the client renders with rules of their own: neither a
    # QualifiedName nor a structure converts to a string on its own.
    objects.add_variable(
        ua.NodeId("qualified.name", idx),
        ua.QualifiedName("QualifiedNameValue", idx),
        ua.Variant(ua.QualifiedName("Red", idx), ua.VariantType.QualifiedName),
    )

    objects.add_variable(
        ua.NodeId("range", idx),
        ua.QualifiedName("RangeValue", idx),
        ua.Variant(ua.Range(Low=0.0, High=100.0), ua.VariantType.ExtensionObject),
    )

    @uamethod
    def multiply(parent, x, y):
        return x * y

    objects.add_method(
        ua.NodeId("multiply", idx),
        ua.QualifiedName("Multiply", idx),
        multiply,
        [ua.VariantType.Double, ua.VariantType.Double],
        [ua.VariantType.Double],
    )

    server.start()
    try:
        print(f"ENDPOINT {endpoint}", flush=True)
        print(f"NODE ns={idx};s=the.answer", flush=True)
        print(f"COUNTER ns={idx};s=counter", flush=True)
        print(f"QUALIFIED ns={idx};s=qualified.name", flush=True)
        print(f"RANGE ns={idx};s=range", flush=True)
        print(f"METHOD ns={idx};s=multiply", flush=True)
        print("OBJECTS ns=0;i=85", flush=True)
        if server_certificate is not None:
            print(f"SERVER_CERT {server_certificate}", flush=True)
        print("READY", flush=True)

        # Drive the counter so subscriptions receive data-change notifications and
        # history accumulates samples.
        tick = 0.0
        while True:
            tick += 1.0
            counter.write_value(tick)
            time.sleep(0.2)
    except KeyboardInterrupt:  # pragma: no cover - graceful Ctrl+C shutdown
        pass
    finally:
        server.stop()
        if certificate_directory is not None:
            certificate_directory.cleanup()
    return 0


if __name__ == "__main__":
    sys.exit(main())
