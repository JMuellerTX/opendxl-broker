#!/bin/bash

DXLBROKER_DIR=/dxlbroker
DXLBROKER_APP=/dxlbroker/bin/dxlbroker
DXLBROKER_CONFIG_DIR=$DXLBROKER_DIR/config
DXLBROKER_CONFIG_FILE=$DXLBROKER_CONFIG_DIR/dxlbroker.conf.tmpl
DXLBROKER_POLICY_DIR=$DXLBROKER_DIR/policy
DXLBROKER_GENERAL_POLICY_FILE=$DXLBROKER_POLICY_DIR/general.policy
DXLBROKER_BROKER_STATE_POLICY_FILE=$DXLBROKER_POLICY_DIR/brokerstate.policy
DXLBROKER_TOPIC_AUTH_POLICY_FILE=$DXLBROKER_POLICY_DIR/topicauth.policy
DXLBROKER_LIB_DIR=$DXLBROKER_DIR/lib
DXLBROKER_CONSOLE_DIR=$DXLBROKER_DIR/console
DXLBROKER_CONSOLE_CONFIG_DIR=$DXLBROKER_CONSOLE_DIR/config
DXLBROKER_CONSOLE_CONFIG_FILE=$DXLBROKER_CONSOLE_CONFIG_DIR/dxlconsole.config
DXLBROKER_CONSOLE_LOGGING_FILE=$DXLBROKER_CONSOLE_CONFIG_DIR/logging.config
DXLBROKER_CONSOLE_CLIENT_CONFIG_FILE=$DXLBROKER_CONSOLE_CONFIG_DIR/dxlclient.config
DXLBROKER_CONSOLE_CLIENT_CONFIG_TMPL_FILE=$DXLBROKER_CONSOLE_CONFIG_DIR/dxlclient.config.tmpl

MSGPACK_LIB=$DXLBROKER_LIB_DIR/libmsgpackc.so.2.0.0
MSGPACK_LIB_SYMLINK1=$DXLBROKER_LIB_DIR/libmsgpackc.so.2
MSGPACK_LIB_SYMLINK2=$DXLBROKER_LIB_DIR/libmsgpackc.so

DVOL=/dxlbroker-volume
DVOL_CONFIG_DIR=$DVOL/config
DVOL_CONFIG_FILE=$DVOL_CONFIG_DIR/dxlbroker.conf
DVOL_POLICY_DIR=$DVOL/policy
DVOL_GENERAL_POLICY_FILE=$DVOL_POLICY_DIR/general.policy
DVOL_BROKER_STATE_POLICY_FILE=$DVOL_POLICY_DIR/brokerstate.policy
DVOL_TOPIC_AUTH_POLICY_FILE=$DVOL_POLICY_DIR/topicauth.policy
DVOL_CONFIG_DEFAULTS_FILE=$DVOL_CONFIG_DIR/dxlbroker.conf.defaults
DVOL_CONSOLE_CONFIG_DIR=$DVOL/config/console
DVOL_CONSOLE_CONFIG_FILE=$DVOL_CONSOLE_CONFIG_DIR/dxlconsole.config
DVOL_CONSOLE_LOGGING_FILE=$DVOL_CONSOLE_CONFIG_DIR/logging.config
DVOL_CONSOLE_CLIENT_CONFIG_FILE=$DVOL_CONSOLE_CONFIG_DIR/dxlclient.config
DVOL_CONSOLE_CLIENT_CONFIG_TMPL_FILE=$DVOL_CONSOLE_CONFIG_DIR/dxlclient.config.tmpl
DVOL_CONSOLE_CRED_FILE=$DVOL_CONSOLE_CONFIG_DIR/console-credentials
DVOL_POLICY_DIR=$DVOL/policy
DVOL_KEYSTORE_DIR=$DVOL/keystore
DVOL_LOGS_DIR=$DVOL/logs
DVOL_CLIENT_CA_CERT_FILE=$DVOL_KEYSTORE_DIR/ca-client.crt
DVOL_CLIENT_CA_KEY_FILE=$DVOL_KEYSTORE_DIR/ca-client.key
DVOL_BROKER_CA_CERT_FILE=$DVOL_KEYSTORE_DIR/ca-broker.crt
DVOL_BROKER_CA_KEY_FILE=$DVOL_KEYSTORE_DIR/ca-broker.key
DVOL_BROKER_CA_CSR_FILE=$DVOL_KEYSTORE_DIR/ca-broker.csr
DVOL_BROKER_CAS_LIST_FILE=$DVOL_KEYSTORE_DIR/ca-brokers.lst
DVOL_BROKER_CERT_FILE=$DVOL_KEYSTORE_DIR/broker.crt
DVOL_BROKER_KEY_FILE=$DVOL_KEYSTORE_DIR/broker.key
DVOL_BROKER_CSR_FILE=$DVOL_KEYSTORE_DIR/broker.csr
DVOL_BROKER_V3_EXT_FILE=$DVOL_KEYSTORE_DIR/v3.ext
REQUIRED_CA_FILES=($DVOL_CLIENT_CA_CERT_FILE $DVOL_BROKER_CA_CERT_FILE $DVOL_BROKER_CERT_FILE $DVOL_BROKER_KEY_FILE)

CERT_PASS=OpenDxlBroker
CERT_DAYS=3650

#
# Function that is invoked when the script fails.
#
# $1 - The message to display prior to exiting.
#
function fail() {
    echo $1
    echo "Exiting."
    exit 1
}

#
# Link libraries
#

if [ ! -f $MSGPACK_LIB_SYMLINK1 ]; then
    ln -s $MSGPACK_LIB $MSGPACK_LIB_SYMLINK1 || { fail 'Error creating message pack symbolic link (1).'; }
fi
if [ ! -f $MSGPACK_LIB_SYMLINK2 ]; then
    ln -s $MSGPACK_LIB $MSGPACK_LIB_SYMLINK2 || { fail 'Error creating message pack symbolic link (2).'; }
fi

#
# Create directories
#

if [ ! -d $DVOL_CONFIG_DIR ]; then
    echo "Creating config directory..."
    mkdir -p $DVOL_CONFIG_DIR || { fail 'Error creating config directory.'; }
fi
if [ ! -d $DVOL_CONSOLE_CONFIG_DIR ]; then
    echo "Creating console config directory..."
    mkdir -p $DVOL_CONSOLE_CONFIG_DIR || { fail 'Error creating console config directory.'; }
fi
if [ ! -d $DVOL_POLICY_DIR ]; then
    echo "Creating policy directory..."
    mkdir -p $DVOL_POLICY_DIR || { fail 'Error creating policy directory.'; }
fi
if [ ! -d $DVOL_KEYSTORE_DIR ]; then
    echo "Creating keystore directory..."
    mkdir -p $DVOL_KEYSTORE_DIR || { fail 'Error creating keystore directory.'; }
fi
if [ ! -d $DVOL_LOGS_DIR ]; then
    echo "Creating logs directory..."
    mkdir -p $DVOL_LOGS_DIR || { fail 'Error creating logs directory.'; }
fi

#
# Console configuration files
#
if [ ! -f $DVOL_CONSOLE_CONFIG_FILE ]; then
    cp $DXLBROKER_CONSOLE_CONFIG_FILE $DVOL_CONSOLE_CONFIG_FILE \
        || { fail 'Error copying console configuration file.'; }
    sed -i "s,@CLIENT_CA_CERT_FILE@,$DVOL_CLIENT_CA_CERT_FILE,g" $DVOL_CONSOLE_CONFIG_FILE \
        || { fail 'Error setting CA certificate file in console configuration file.'; }
    sed -i "s,@CLIENT_CA_KEY_FILE@,$DVOL_CLIENT_CA_KEY_FILE,g" $DVOL_CONSOLE_CONFIG_FILE \
        || { fail 'Error setting CA key file in console configuration file.'; }
    sed -i "s,@BROKER_CA_BUNDLE_FILE@,$DVOL_BROKER_CA_CERT_FILE,g" $DVOL_CONSOLE_CONFIG_FILE \
        || { fail 'Error setting broker CA bundle file in console configuration file.'; }
    sed -i "s,@CLIENT_CA_PASSWORD@,$CERT_PASS,g" $DVOL_CONSOLE_CONFIG_FILE \
        || { fail 'Error setting client CA password in console configuration file.'; }
    sed -i "s,@CLIENT_CONFIG_TMPL_FILE@,$DVOL_CONSOLE_CLIENT_CONFIG_TMPL_FILE,g" $DVOL_CONSOLE_CONFIG_FILE \
        || { fail 'Error setting client configuration template file in console configuration file.'; }
    sed -i "s,@BROKER_STATE_POLICY_FILE@,$DVOL_BROKER_STATE_POLICY_FILE,g" $DVOL_CONSOLE_CONFIG_FILE \
        || { fail 'Error setting broker state policy file in console configuration file.'; }
fi
# Contains the console password and the password of the client CA key. (On every
# start, volumes of earlier versions have it readable for everyone)
chmod 600 "$DVOL_CONSOLE_CONFIG_FILE" \
    || echo "WARNING: unable to restrict access to $DVOL_CONSOLE_CONFIG_FILE" >&2
if [ ! -f $DVOL_CONSOLE_CLIENT_CONFIG_FILE ]; then
    cp $DXLBROKER_CONSOLE_CLIENT_CONFIG_FILE $DVOL_CONSOLE_CLIENT_CONFIG_FILE \
        || { fail 'Error copying console client configuration file.'; }
fi
if [ ! -f $DVOL_CONSOLE_LOGGING_FILE ]; then
    cp $DXLBROKER_CONSOLE_LOGGING_FILE $DVOL_CONSOLE_LOGGING_FILE \
        || { fail 'Error copying console logging configuration file.'; }
fi
if [ ! -f $DVOL_CONSOLE_CLIENT_CONFIG_TMPL_FILE ]; then
    cp $DXLBROKER_CONSOLE_CLIENT_CONFIG_TMPL_FILE $DVOL_CONSOLE_CLIENT_CONFIG_TMPL_FILE \
        || { fail 'Error copying console client configuration template file.'; }
fi

#
# Console credentials (applied on every start, environment driven)
#
# The MQTT and WebSockets listeners need no credentials at all: they require a
# client certificate, so the fabric is protected by mutual TLS rather than by a
# password. The console on 8443 is the exception, and it is the part that matters,
# because the console holds the client CA and signs certificates - whoever reaches
# it can mint an identity for the fabric. It therefore has no default password:
# one is generated on first start and kept in the volume.
#
#   DXL_CONSOLE_ENABLED=false  do not start the console. The container then has no
#                              credentials of any kind. Nothing can be provisioned
#                              against it either, so bring your own certificates.
#   DXL_CONSOLE_USER           console user (default: admin)
#   DXL_CONSOLE_PASSWORD       use this password instead of generating one. The
#                              value "random" forces a new one even when the volume
#                              already holds credentials.
#
# Scripts should supply the password: `-e DXL_CONSOLE_PASSWORD=...` needs no
# read-back and keeps the value out of the container log. For a container started
# by hand, the generated password is printed once here and can be read back later
# with `docker exec <container> /dxlbroker/console-credentials.sh`.
#
CONSOLE_ENABLED="${DXL_CONSOLE_ENABLED:-true}"
case "$CONSOLE_ENABLED" in
    true|false) ;;
    *) fail "Unknown DXL_CONSOLE_ENABLED '$CONSOLE_ENABLED' (expected true or false)." ;;
esac

if [ "$CONSOLE_ENABLED" = "true" ]; then
    CONSOLE_USER="${DXL_CONSOLE_USER:-admin}"
    CONSOLE_PASSWORD="${DXL_CONSOLE_PASSWORD:-}"
    CONSOLE_SOURCE=""

    if [ -n "$CONSOLE_PASSWORD" ] && [ "$CONSOLE_PASSWORD" != "random" ]; then
        CONSOLE_SOURCE="environment"
    elif [ "$CONSOLE_PASSWORD" != "random" ] && [ -r "$DVOL_CONSOLE_CRED_FILE" ]; then
        # A restart must not invalidate the password somebody wrote down.
        CONSOLE_PASSWORD=$(sed -n 's/^password=//p' "$DVOL_CONSOLE_CRED_FILE" | head -1)
        [ -n "$CONSOLE_PASSWORD" ] || CONSOLE_SOURCE="regenerate"
        [ -n "$CONSOLE_PASSWORD" ] && CONSOLE_SOURCE="volume"
    fi

    if [ -z "$CONSOLE_SOURCE" ] || [ "$CONSOLE_SOURCE" = "regenerate" ]; then
        # Alphanumeric on purpose: it travels through configuration files, shell
        # history and a Basic auth header before anyone types it.
        CONSOLE_PASSWORD=$(openssl rand -base64 24 | tr -dc 'A-Za-z0-9' | cut -c1-24) \
            || { fail 'Error generating a console password.'; }
        CONSOLE_SOURCE="generated"
    fi

    case "$CONSOLE_SOURCE" in
        generated)
            echo "  Console credentials: ${CONSOLE_USER} / ${CONSOLE_PASSWORD}"
            echo "  ^ generated for this volume and shown only here. Read it back later with:"
            echo "      docker exec <container> /dxlbroker/console-credentials.sh"
            ;;
        volume)
            echo "  Console credentials: ${CONSOLE_USER} / (kept from the volume)"
            echo "      docker exec <container> /dxlbroker/console-credentials.sh"
            ;;
        environment)
            echo "  Console credentials: ${CONSOLE_USER} / (supplied via DXL_CONSOLE_PASSWORD)"
            ;;
    esac

    # Through the environment rather than as awk -v, which would interpret a
    # backslash in the password as an escape sequence.
    ( umask 077 && CONSOLE_USER="$CONSOLE_USER" CONSOLE_PASSWORD="$CONSOLE_PASSWORD" \
        awk 'BEGIN { u = ENVIRON["CONSOLE_USER"]; p = ENVIRON["CONSOLE_PASSWORD"] }
             /^username=/ { print "username=" u; next }
             /^password=/ { print "password=" p; next }
             { print }' "$DVOL_CONSOLE_CONFIG_FILE" > "$DVOL_CONSOLE_CONFIG_FILE.new" ) \
        || { fail 'Error setting console credentials.'; }
    mv "$DVOL_CONSOLE_CONFIG_FILE.new" "$DVOL_CONSOLE_CONFIG_FILE" \
        || { fail 'Error replacing the console configuration file.'; }

    # Written every start, including when the password came from the environment,
    # so console-credentials.sh answers the same way whatever the source was.
    ( umask 077 && CONSOLE_USER="$CONSOLE_USER" CONSOLE_PASSWORD="$CONSOLE_PASSWORD" \
        awk 'BEGIN {
                 print "# Console credentials for this volume. Read with:"
                 print "#   docker exec <container> /dxlbroker/console-credentials.sh"
                 print "user=" ENVIRON["CONSOLE_USER"]
                 print "password=" ENVIRON["CONSOLE_PASSWORD"]
             }' < /dev/null > "$DVOL_CONSOLE_CRED_FILE" ) \
        || { fail 'Error writing the console credentials file.'; }
else
    echo "  Console: disabled (DXL_CONSOLE_ENABLED=false)"
    rm -f "$DVOL_CONSOLE_CRED_FILE"
fi

#
# Create policy files
#
if [ ! -f $DVOL_GENERAL_POLICY_FILE ]; then
    cp $DXLBROKER_GENERAL_POLICY_FILE $DVOL_GENERAL_POLICY_FILE \
        || { fail 'Error copying general policy file.'; }
fi
if [ ! -f $DVOL_BROKER_STATE_POLICY_FILE ]; then
    cp $DXLBROKER_BROKER_STATE_POLICY_FILE $DVOL_BROKER_STATE_POLICY_FILE \
        || { fail 'Error copying broker state policy file.'; }
fi
if [ ! -f $DVOL_TOPIC_AUTH_POLICY_FILE ]; then
    cp $DXLBROKER_TOPIC_AUTH_POLICY_FILE $DVOL_TOPIC_AUTH_POLICY_FILE \
        || { fail 'Error copying topic authorization policy file.'; }
fi

#
# Create broker configuration file
#

if [ ! -f $DVOL_CONFIG_DEFAULTS_FILE ]; then
    echo "No broker defaults configuration file found, creating one..."
    cp $DXLBROKER_CONFIG_FILE $DVOL_CONFIG_DEFAULTS_FILE || { fail 'Copy failed.'; }

    echo "  Setting broker identifier..."
    BROKERID=$(uuidgen) || { fail 'Broker identifier generation failed.'; }
    sed -i "s/@DXLBROKER_ID@/$BROKERID/g" $DVOL_CONFIG_DEFAULTS_FILE \
        || { fail 'Error setting broker identifier in config file.'; }

    echo "  Updating configuration paths..."
    sed -i "s,@DXLBROKER_POLICYDIR@,$DVOL_POLICY_DIR,g" $DVOL_CONFIG_DEFAULTS_FILE \
        || { fail 'Error setting policy directory in config file.'; }
    sed -i "s,@DXLBROKER_KEYSTOREDIR@,$DVOL_KEYSTORE_DIR,g" $DVOL_CONFIG_DEFAULTS_FILE \
        || { fail 'Error setting keystore directory in config file.'; }
    sed -i "s,@DXLBROKER_LOGDIR@,$DVOL_LOGS_DIR,g" $DVOL_CONFIG_DEFAULTS_FILE \
        || { fail 'Error setting logs directory in config file.'; }
fi

#
# TLS cipher configuration (applied on every start, environment driven)
#
# DXL_TLS_MODE selects a predefined cipher list for the MQTT listener:
#   modern   - forward-secrecy suites first, AES128-SHA256 (RSA key transport)
#              as fallback: behaves like Trellix DXL Broker >= 6.1.1 (default)
#   legacy   - RSA key transport only (AES128-SHA256 and friends): behaves
#              like DXL brokers before 6.1.1 (no forward secrecy)
#   pfs-only - ECDHE/DHE suites only (FIPS 140-3 oriented profile)
#   trellix-6.1 - the exact 12 suites a Trellix DXL Broker 6.1.3.55 offers,
#              measured against one in a lab: four ECDHE (secp256r1) plus
#              eight RSA key transport, and no DHE. Use this to test against
#              what production actually presents rather than a superset of it;
#              "modern" additionally offers DHE, so it is a compatibility
#              target, not a faithful mock.
# DXL_TLS_CIPHERS overrides the list with an explicit OpenSSL cipher string.
# A user-provided ciphers= line in dxlbroker.conf still takes precedence
# over the defaults file edited here.
#
# The cipher list only covers TLS 1.2 and below - the TLS 1.3 suites are a
# separate list that an OpenSSL cipher string does not reach. Since this
# broker builds against OpenSSL 3/4 it would otherwise negotiate TLS 1.3 in
# every mode, including the two that exist to imitate a broker that cannot:
# "legacy" (pre-6.1.1, OpenSSL 1.0.x) and "trellix-6.1" (measured 6.1.3.55).
# Those two therefore pin tlsVersion=tlsv1.2; "modern" and "pfs-only" stay
# open so the TLS 1.3 path of this fork remains testable.
# DXL_TLS_VERSION overrides the pin (tlsv1.2, tlsv1.3, or empty for "any").
#
case "${DXL_TLS_MODE:-modern}" in
    modern)   TLS_MODE_CIPHERS="ECDHE+AESGCM:ECDHE+AES:DHE+AES:AES128-SHA256:!aNULL:!eNULL:!MD5:!3DES"
              TLS_MODE_VERSION="" ;;
    legacy)   TLS_MODE_CIPHERS="AES128-SHA256:AES256-SHA256:AES128-GCM-SHA256:AES256-GCM-SHA384:!aNULL:!eNULL"
              TLS_MODE_VERSION="tlsv1.2" ;;
    pfs-only) TLS_MODE_CIPHERS="ECDHE+AESGCM:ECDHE+AES:DHE+AES:!aNULL:!eNULL:!MD5:!3DES"
              TLS_MODE_VERSION="" ;;
    trellix-6.1) TLS_MODE_CIPHERS="ECDHE-RSA-AES256-GCM-SHA384:ECDHE-RSA-AES128-GCM-SHA256:ECDHE-RSA-AES256-SHA384:ECDHE-RSA-AES128-SHA256:AES256-GCM-SHA384:AES128-GCM-SHA256:CAMELLIA256-SHA:CAMELLIA128-SHA:AES256-SHA256:AES256-SHA:AES128-SHA256:AES128-SHA"
              TLS_MODE_VERSION="tlsv1.2" ;;
    *) fail "Unknown DXL_TLS_MODE '$DXL_TLS_MODE' (expected modern, legacy, pfs-only or trellix-6.1)." ;;
esac
TLS_CIPHERS="${DXL_TLS_CIPHERS:-$TLS_MODE_CIPHERS}"
TLS_VERSION="${DXL_TLS_VERSION-$TLS_MODE_VERSION}"
case "$TLS_VERSION" in
    ""|tlsv1.2|tlsv1.3) ;;
    *) fail "Unknown DXL_TLS_VERSION '$TLS_VERSION' (expected tlsv1.2, tlsv1.3 or empty)." ;;
esac
echo "  TLS cipher mode: ${DXL_TLS_MODE:-modern} (${TLS_CIPHERS})"
echo "  TLS version: ${TLS_VERSION:-any (TLS 1.2 and up)}"
TLS_CIPHERS="$TLS_CIPHERS" TLS_VERSION="$TLS_VERSION" \
    awk 'BEGIN { c = ENVIRON["TLS_CIPHERS"]; v = ENVIRON["TLS_VERSION"]; found_v = 0 }
         /^ciphers=/ { print "ciphers=" c; next }
         /^tlsVersion=/ { print "tlsVersion=" v; found_v = 1; next }
         { print }
         END {
             if (!found_v) {
                 print ""
                 print "# The TLS protocol version the listeners are pinned to (DXL_TLS_VERSION)"
                 print "tlsVersion=" v
             }
         }' "$DVOL_CONFIG_DEFAULTS_FILE" > "$DVOL_CONFIG_DEFAULTS_FILE.new" \
    || { fail 'Error setting TLS configuration in config file.'; }
mv "$DVOL_CONFIG_DEFAULTS_FILE.new" "$DVOL_CONFIG_DEFAULTS_FILE" \
    || { fail 'Error replacing broker defaults configuration file.'; }

#
# Client connect/disconnect events (applied on every start, environment driven)
#
# DXL_SEND_CONNECT_EVENTS=true makes the broker publish
# /mcafee/event/dxl/clientregistry/connect and /disconnect for every client
# (broker setting sendConnectEvents). The connect event of this fork carries
# tlsVersion, cipher, certThumbprint, remoteAddress and protocol in addition
# to clientGuid - the input a monitoring sensor needs. Off by default, like
# upstream and like a Trellix DXL broker (measured: neither sends them).
#
SEND_CONNECT_EVENTS="${DXL_SEND_CONNECT_EVENTS:-false}"
case "$SEND_CONNECT_EVENTS" in
    true|false) ;;
    *) fail "Unknown DXL_SEND_CONNECT_EVENTS '$SEND_CONNECT_EVENTS' (expected true or false)." ;;
esac
echo "  Client connect events: ${SEND_CONNECT_EVENTS}"
if grep -q '^sendConnectEvents=' $DVOL_CONFIG_DEFAULTS_FILE; then
    sed -i "s|^sendConnectEvents=.*|sendConnectEvents=${SEND_CONNECT_EVENTS}|" $DVOL_CONFIG_DEFAULTS_FILE \
        || { fail 'Error setting sendConnectEvents in config file.'; }
else
    printf '\n# Whether client connect/disconnect events are published (DXL_SEND_CONNECT_EVENTS)\nsendConnectEvents=%s\n' "$SEND_CONNECT_EVENTS" >> $DVOL_CONFIG_DEFAULTS_FILE \
        || { fail 'Error adding sendConnectEvents to config file.'; }
fi

#
# Read broker identifier from configuration file
#

BROKER_ID=$(awk -F"brokerId *= *" '{printf $2}' "$DVOL_CONFIG_DEFAULTS_FILE")
if [ -z "$BROKER_ID" ]; then
    fail 'Unable to find broker identifier in configuration file.'
fi

#
# Check and possibly generate certificate information
#

# Check to see if any of the required CA files exist
found_ca_file=false
for f in "${REQUIRED_CA_FILES[@]}"
do
    if [ -f $f ]; then
        found_ca_file=true
        break
	fi
done

if [ $found_ca_file = true ]
then
    # At least one file exists, make sure they all exist
    found_all_files=true
    for f in "${REQUIRED_CA_FILES[@]}"
    do
        if [ ! -f $f ]; then
            found_all_files=false
            echo "Required CA file not found: $f"
        fi
    done
    if [ $found_all_files = false ]; then
        fail 'Required CA files were not found.'
    fi
else
    # No CA files exist, generate them.
    echo "Generating certificate files..."

    # Create Client CA (umask 077 so generated private keys are owner-only)
    # keyUsage: RFC 5280 requires it for CA certificates (strict verifiers such
    # as the default Python >= 3.13 ssl context reject CA certificates without it)
    ( umask 077 && DXL_CERT_PASS="$CERT_PASS" openssl req -new -passout env:DXL_CERT_PASS \
        -subj "/CN=OpenDxlClientCA-$BROKER_ID" -x509 -days "$CERT_DAYS" \
        -extensions v3_ca -addext "keyUsage=critical,keyCertSign,cRLSign" \
        -keyout "$DVOL_CLIENT_CA_KEY_FILE" -out "$DVOL_CLIENT_CA_CERT_FILE" ) \
        || { fail 'Error creating client CA.'; }

    # Generate Broker CA CSR
    ( umask 077 && openssl req -out "$DVOL_BROKER_CA_CSR_FILE" \
        -subj "/CN=OpenDxlBrokerCA-$BROKER_ID" -new -newkey rsa:2048 -nodes \
        -keyout "$DVOL_BROKER_CA_KEY_FILE" ) \
        || { fail 'Error generating broker CA certificate signing request.'; }

    # Create V3 extension file (CA is true)
    printf "basicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign,cRLSign\n" > "$DVOL_BROKER_V3_EXT_FILE" \
        || { fail 'Error creating broker CA V3 extension file.'; }

    # Sign Broker CA CSR
    DXL_CERT_PASS="$CERT_PASS" openssl x509 -req -passin env:DXL_CERT_PASS \
        -in "$DVOL_BROKER_CA_CSR_FILE" -CA "$DVOL_CLIENT_CA_CERT_FILE" \
        -CAkey "$DVOL_CLIENT_CA_KEY_FILE" -CAcreateserial -out "$DVOL_BROKER_CA_CERT_FILE" -days "$CERT_DAYS" \
        -extfile "$DVOL_BROKER_V3_EXT_FILE" \
        || { fail 'Error signing broker CA.'; }

    # Capture Broker CA fingerprint
    openssl x509 -in "$DVOL_BROKER_CA_CERT_FILE" -fingerprint -noout \
        | sed -e 's/://g' -e 's/.*=\(.*\)/\L\1/' > "$DVOL_BROKER_CAS_LIST_FILE" \
        || { fail 'Error determining broker CA fingerprint'; }

    # Append Client CA to Broker CA
    cat "$DVOL_CLIENT_CA_CERT_FILE" >> "$DVOL_BROKER_CA_CERT_FILE" \
        || { fail 'Unable to append Client CA to Broker CA.'; }

    # Create broker CSR
    ( umask 077 && openssl req -out "$DVOL_BROKER_CSR_FILE" \
        -subj "/CN=OpenDxlBroker-$BROKER_ID" -new -newkey rsa:2048 -nodes \
        -keyout "$DVOL_BROKER_KEY_FILE" ) \
        || { fail 'Error generating broker CSR.'; }

    # Create V3 extension file (CA is false)
    # clientAuth: the broker certificate is also used as client certificate by
    # the embedded console and for bridging
    printf "basicConstraints=CA:FALSE\nkeyUsage=digitalSignature,keyEncipherment\nextendedKeyUsage=serverAuth,clientAuth\n" > "$DVOL_BROKER_V3_EXT_FILE" \
        || { fail 'Error creating broker V3 extension file.'; }

    # Sign the Broker CSR
    DXL_CERT_PASS="$CERT_PASS" openssl x509 -req -passin env:DXL_CERT_PASS \
        -in "$DVOL_BROKER_CSR_FILE" -CA "$DVOL_BROKER_CA_CERT_FILE" \
        -CAkey "$DVOL_BROKER_CA_KEY_FILE" -CAcreateserial -out "$DVOL_BROKER_CERT_FILE" -days "$CERT_DAYS" \
        -extfile "$DVOL_BROKER_V3_EXT_FILE" \
        || { fail 'Error signing broker CSR.'; }

    # Remove temporary files
    rm -f $DVOL_KEYSTORE_DIR/*.csr
    rm -f $DVOL_BROKER_V3_EXT_FILE
fi

# Run the broker console, unless it was switched off above
if [ "$CONSOLE_ENABLED" = "true" ]; then
    cd $DXLBROKER_CONSOLE_DIR || { fail 'Unable to change to broker console directory.'; }
    /opt/dxlconsole/bin/python -m dxlconsole $DVOL_CONSOLE_CONFIG_DIR $BROKER_ID &
fi
