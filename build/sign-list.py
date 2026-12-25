#!/usr/bin/env python3
"""Let GitHub and Sigstore confirm that this workflow made a list of boot files.

Usage: sign-list.py LIST PROOF

Only works in the job "sign" of the workflow. There is no key to keep:

1. Make a new key.
2. Ask GitHub for a token that says which repository, workflow and environment
   this job belongs to.
3. Sigstore checks the token and writes the same facts into a certificate for
   the key. It is valid for ten minutes and is listed in a public log.
4. Sign LIST with the key, and write the signature and the certificates to
   PROOF. The format is in VtoyCert.h.

The key is only in a temporary folder of the job and is deleted at the end.
Needs openssl 3.
"""
import base64
import json
import os
import subprocess
import sys
import tempfile
import urllib.request

# https://github.com/sigstore/fulcio/blob/main/fulcio.proto, CreateSigningCertificate
FULCIO = "https://fulcio.sigstore.dev/api/v2/signingCert"


def get_json(url, data=None, headers=None):
    request = urllib.request.Request(url, data, headers or {})
    with urllib.request.urlopen(request, timeout=60) as answer:
        return json.load(answer)


def openssl(*args, data=None):
    return subprocess.run(["openssl", *args], input=data, stdout=subprocess.PIPE, check=True).stdout


source, target = sys.argv[1:]
with open(source, "rb") as f:
    message = f.read()

with tempfile.TemporaryDirectory() as folder:
    key = os.path.join(folder, "key.pem")
    openssl("genpkey", "-algorithm", "EC", "-pkeyopt", "ec_paramgen_curve:P-256", "-out", key)

    # https://docs.github.com/en/actions/reference/security/oidc
    token = get_json(os.environ["ACTIONS_ID_TOKEN_REQUEST_URL"] + "&audience=sigstore", headers={
        "Authorization": "Bearer " + os.environ["ACTIONS_ID_TOKEN_REQUEST_TOKEN"]})["value"]
    claims = token.split(".")[1]
    subject = json.loads(base64.urlsafe_b64decode(claims + "=" * (-len(claims) % 4)))["sub"]
    print("GitHub says this is", subject)

    # Signing the subject shows that the key is ours.
    answer = get_json(FULCIO, json.dumps({
        "credentials": {"oidcIdentityToken": token},
        "publicKeyRequest": {
            "publicKey": {"algorithm": "ECDSA", "content": openssl("pkey", "-in", key, "-pubout").decode()},
            "proofOfPossession": base64.b64encode(
                openssl("dgst", "-sha256", "-sign", key, data=subject.encode())).decode(),
        },
    }).encode(), {"Content-Type": "application/json"})
    chain = (answer.get("signedCertificateEmbeddedSct") or answer["signedCertificateDetachedSct"])["chain"]
    signature = openssl("dgst", "-sha256", "-sign", key, data=message)

parts = [signature]
for pem in chain["certificates"][:2]:
    print(openssl("x509", "-noout", "-text", data=pem.encode()).decode())
    parts.append(openssl("x509", "-outform", "der", data=pem.encode()))
with open(target, "wb") as f:
    for part in parts:
        f.write(len(part).to_bytes(2, "big") + part)
