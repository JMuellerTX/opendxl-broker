[![Actions Status](https://github.com/opendxl/opendxl-broker/workflows/Build/badge.svg)](https://github.com/opendxl/opendxl-broker/actions)
[![License](https://img.shields.io/badge/License-Apache%202.0-blue.svg)](https://opensource.org/licenses/Apache-2.0)
[![Docker Build Status](https://img.shields.io/docker/cloud/build/opendxl/opendxl-broker.svg)](https://hub.docker.com/r/opendxl/opendxl-broker/)


# OpenDXL Broker

## Overview


The OpenDXL Broker is an open source version of a [Data Exchange Layer](http://www.mcafee.com/us/solutions/data-exchange-layer.aspx) (DXL) broker. The broker executes in a standalone mode and does not require an external management interface. The only currently supported packaged delivery mechanism for the OpenDXL Broker is a [Docker](https://www.docker.com/) image. 

The OpenDXL Broker Docker image is available at the following location within [Docker Hub](https://hub.docker.com):

[https://hub.docker.com/r/opendxl/opendxl-broker/](https://hub.docker.com/r/opendxl/opendxl-broker/)

## This fork

The image on Docker Hub was last built in 2021 on Debian stretch with OpenSSL 1.0.2.
Every cipher suite it offers uses RSA key transport, so a current Python, JDK or
Node.js refuses the handshake with it out of the box. This fork rebuilds it on current
bases against **OpenSSL 4.0.2**, with forward secrecy, TLS 1.3 and a Python 3 console:

```bash
docker pull ghcr.io/jmuellertx/opendxl-broker:debian      # or :almalinux
```

### Runtime settings

All of them are read on **every** start, so recreating the container against the same
volume is enough to change one.

| Variable | Default | Effect |
|---|---|---|
| `DXL_TLS_MODE` | `modern` | Cipher profile: `modern`, `legacy`, `pfs-only`, `trellix-6.1`. It also fixes the protocol ceiling, which a cipher list cannot: `legacy` and `trellix-6.1` pin TLS 1.2, because the brokers they imitate cannot do 1.3. |
| `DXL_TLS_CIPHERS` | — | An explicit OpenSSL cipher string instead of a profile. |
| `DXL_TLS_VERSION` | from the profile | `tlsv1.2` or `tlsv1.3` to pin both listeners; empty negotiates the highest both ends support. |
| `DXL_CONSOLE_PASSWORD` | *generated* | See below. `random` forces a new one. |
| `DXL_CONSOLE_USER` | `admin` | Console user. |
| `DXL_CONSOLE_ENABLED` | `true` | `false` does not start the console at all. |
| `DXL_SEND_CONNECT_EVENTS` | `false` | Publish client connect/disconnect events, with TLS version, cipher and certificate thumbprint. |

### Credentials

MQTT on 8883 and WebSockets on 443 have **no credentials and need none**: both require a
client certificate, so the fabric is held by mutual TLS. The console on 8443 is the
exception and the one that matters, because it holds the client CA and signs
certificates - whoever reaches it can mint an identity for the fabric.

**This image has no default console password.** One is generated on first start, kept in
the volume so a restart does not invalidate it, and printed once:

```
  Console credentials: admin / htBWHXymBDZ2y75K6GQ27AQC
  ^ generated for this volume and shown only here. Read it back later with:
      docker exec <container> /dxlbroker/console-credentials.sh
```

A script should supply one instead - then nothing is generated, and the value never
reaches the container log:

```bash
docker run -d --name dxlbroker -p 8883:8883 -p 127.0.0.1:8443:8443 -p 8444:443 \
  -e DXL_CONSOLE_PASSWORD="$(openssl rand -hex 16)" ghcr.io/jmuellertx/opendxl-broker:debian
```

With `DXL_CONSOLE_ENABLED=false` the container has no credentials at all; nothing can be
provisioned against it, so bring certificates issued earlier.

### Receiving events as requests

A service can ask the broker to deliver events to it as requests, by adding this metadata
to its registration:

| Metadata | Example | Meaning |
|---|---|---|
| `eventToRequestTopic`, or any name starting with it | `/sample/event/#` | Event topic, optionally with a wildcard as its last level. |
| `eventToRequestPrefix` | `/request` | Put in front of the event topic to form the request topic. |

With these values an event on `/sample/event/a` also becomes a request on
`/request/sample/event/a`, which goes to one of the services that offer that request topic
and carry matching metadata themselves. There is one request per prefix, so services with
different prefixes all see the event.

- The client hosting the service must be authorized to receive both the event topic and the
  request topic.
- The client sending the event must be authorized to send to the request topic, just as if it
  had sent the request itself. Otherwise the event is only delivered as an event.
- Events sent to specific brokers, clients or tenants only reach a service that is among them.
- The request carries the payload of the event, but not its other fields (such as `dxl.certs`).
- At most 32 different prefixes can be used per client certificate (client GUID), counted over
  all of its connections; further ones are ignored, with a warning in the broker log. Prefixes
  in use are kept until no service uses them any more, then a waiting one takes the place.
- The request topic can have at most 65535 bytes, the limit of MQTT, and at most 200 separators
  (see below). A registered event topic that is too long together with the prefix is ignored, and
  so is a single event whose request topic would exceed one of these limits.
- In multi-tenant mode only services of the operator can receive events as requests.
- Never transformed: events of the broker itself (`/mcafee/event/dxl/`), and events whose
  request topic would start with `/mcafee/service/dxl/`, `/mcafee/event/dxl/` or `/mcafee/client/`.
- Ignored in the metadata: the topics `#` and `/#`, wildcards anywhere but in the last level,
  `+`, and an empty prefix or one containing a wildcard or a NUL character.

### Limits for topics

- A topic can have at most 200 separators (`/`), just as in current versions of Mosquitto. A client
  that publishes to a deeper topic, subscribes to or unsubscribes from one is disconnected. The
  work for a message grows with the levels of its topic, so a single message could otherwise block
  the broker for everyone else.
- The topic of a will has to meet the same requirements as that of any other message: a client
  whose will has a wildcard (`#`, `+`) in its topic, or too many levels, cannot connect.
- The `replyToTopic` of a request can have neither wildcards nor too many levels. The client also
  has to be authorized to send to it, except for `/mcafee/client/...`, which the DXL clients use.
  The broker drops other requests without an answer, but logs their number.
- A message that only exceeds `messageSizeLimit` once the broker has added its own fields still
  reaches the clients of this broker, but is not forwarded to other brokers. They would close the
  connection between the brokers because of it.

### Services are only removed when they are gone

If a request reaches nobody, the broker answers it with the error "unable to locate service for
request" (`0x80000001`), and removes the service from the registry. It only does the latter if the
service would have received the request. Otherwise any client could remove the services of others,
as it chooses the `serviceId` of a request independently of its topic. All of the following is
required:

- The request was routed to the broker and the connection (client instance) that host the service.
- Its topic matches one of the request channels of the service.
- The client hosting the service is authorized to receive the topic.
- In multi-tenant mode: the service is available for the tenant of the sender, and the request was
  sent to the tenant of the service.

If a client sets the `serviceId` of a request, it cannot choose the destination brokers and clients
as well: they are ignored, and the request goes to where the service is registered.

The error contains the `serviceId` of the request if the broker does not know the service (any
more), and none if the service exists but does not match the request. Other brokers that receive
such an error remove the service only if it is registered at the broker that sent the error. So a
service that has meanwhile moved to another broker remains.

A request to the broker itself (such as a service registration) that it cannot process, for example
with a negative `ttlMins`, is answered with the same error code and a description, instead of no
answer at all.

A service can have at most 1000 request channels, each within the limits for topics above. A
registration that exceeds this is rejected with an error.

### TLS sessions are not resumed

Neither listener issues session tickets, so each connection does a full handshake. When a session is
resumed the client certificate is not verified again, and the check for revoked certificates would
be skipped.

### Only DXL messages are forwarded

The broker sets the sender of each message (client, broker, tenant and `dxl.certs`). It cannot do
so if it is unable to parse the message, so it drops messages of clients that are not valid DXL
messages, instead of forwarding them unchanged. This also applies to messages that are nearly
valid, such as one with `nil` as its payload or a number as the value of one of its other fields.
The number of dropped messages is logged, at most once a minute.

The same applies to other messages a client can cause at will, such as "Not authorized for send":
one of them is logged with its details, and those of the following minute are only counted. With
`logLevel=debug` each message rejected by the topic authorization is logged. If there is no further
one, the number is logged on its own ("Since the last report: ..."), with the same log level.

### Testing against all four profiles at once

```bash
DXL_CONSOLE_PASSWORD=$(openssl rand -hex 16) \
  docker compose -f docker-compose.test.yml up -d --wait
```

Four brokers on `127.0.0.1`, one per TLS profile, each with its own volume and CA.
`--wait` blocks until every one reports healthy.

Full documentation of the fork: the [opendxl-docs repository](https://github.com/JMuellerTX/opendxl-docs), broker pages under docs/broker/.

## Documentation

See the [Wiki](https://github.com/opendxl/opendxl-broker/wiki) for installation, configuration, and usage instructions for the OpenDXL Broker.

## Bugs and Feedback

For bugs, questions and discussions please use the [GitHub Issues](https://github.com/opendxl/opendxl-broker/issues).

## LICENSE

Copyright 2018 McAfee, LLC

Licensed under the Apache License, Version 2.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at

http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software distributed under the License is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. See the License for the specific language governing permissions and limitations under the License.

