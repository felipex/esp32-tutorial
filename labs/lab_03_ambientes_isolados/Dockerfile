ARG IDF_VERSION=v6.1
FROM espressif/idf:${IDF_VERSION}

ARG IDF_TARGET=esp32
ENV IDF_TARGET=${IDF_TARGET}

WORKDIR /project

COPY . .

RUN cd "${IDF_PATH}" && . ./export.sh && cd /project && \
    idf.py set-target "${IDF_TARGET}" && idf.py build
