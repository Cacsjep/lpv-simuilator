ARG ARCH=aarch64
ARG VERSION=12.5.1
ARG UBUNTU_VERSION=24.04
ARG REPO=axisecp

FROM ${REPO}/acap-native-sdk:${VERSION}-${ARCH}-ubuntu${UBUNTU_VERSION}

# Install git for cloning civetweb
RUN apt-get update && apt-get install -y git && rm -rf /var/lib/apt/lists/*

# Build civetweb from source
WORKDIR /opt/build
RUN git clone --depth 1 https://github.com/civetweb/civetweb.git && \
    cd civetweb && \
    . /opt/axis/acapsdk/environment-setup* && \
    make lib WITH_IPV6=0 WITH_WEBSOCKET=0 SSL_LIB= CRYPTO_LIB=

# Copy civetweb to a known location
RUN mkdir -p /opt/civetweb/lib /opt/civetweb/include && \
    cp /opt/build/civetweb/libcivetweb.a /opt/civetweb/lib/ && \
    cp /opt/build/civetweb/include/civetweb.h /opt/civetweb/include/

WORKDIR /opt/app

# Copy source files
COPY ./app/ .

# Create lib directory and copy civetweb
RUN mkdir -p lib && cp /opt/civetweb/lib/libcivetweb.a lib/

# Build the application
RUN . /opt/axis/acapsdk/environment-setup* && \
    acap-build . -a 'lpv_simulator'
