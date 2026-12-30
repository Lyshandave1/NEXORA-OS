/*
 * Mawax OS - Real TLS 1.2 / TLS 1.3 HTTPS Client (/opt/mawax-runtime/bin/mawazos-https)
 *
 * Built against isolated musl 1.2.5 + pinned mbedTLS 3.6.2 (Apache-2.0).
 * Invoked by mawax-netd to perform real encrypted HTTPS GET requests while
 * keeping userland default-deny seccomp-BPF intact.
 *
 * Usage: mawazos-https <host> <port> <path> <out_file> [--insecure-test]
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mbedtls/net_sockets.h"
#include "mbedtls/ssl.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/error.h"

int main(int argc, char **argv)
{
    const char *host, *port, *path, *out_path;
    int insecure = 0;
    mbedtls_net_context server_fd;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context ctr_drbg;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_x509_crt cacert;
    char req[512];
    unsigned char buf[2048];
    int ret, total = 0;
    FILE *fp = NULL;
    char status_line[96] = {0};

    if (argc < 5) {
        fprintf(stderr, "usage: mawazos-https <host> <port> <path> <out_file> [--insecure-test]\n");
        return 2;
    }
    host = argv[1];
    port = argv[2];
    path = argv[3];
    out_path = argv[4];
    if (argc >= 6 && strcmp(argv[5], "--insecure-test") == 0)
        insecure = 1;

    mbedtls_net_init(&server_fd);
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&conf);
    mbedtls_x509_crt_init(&cacert);
    mbedtls_ctr_drbg_init(&ctr_drbg);
    mbedtls_entropy_init(&entropy);

    ret = mbedtls_ctr_drbg_seed(&ctr_drbg, mbedtls_entropy_func, &entropy,
                                (const unsigned char *)"mawazos-https", 13);
    if (ret != 0) goto fail;

    if (!insecure) {
        (void)mbedtls_x509_crt_parse_file(&cacert, "/etc/mawax/certs/ca-bundle.crt");
    }

    ret = mbedtls_net_connect(&server_fd, host, port, MBEDTLS_NET_PROTO_TCP);
    if (ret != 0) goto fail;

    ret = mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT,
                                      MBEDTLS_SSL_TRANSPORT_STREAM,
                                      MBEDTLS_SSL_PRESET_DEFAULT);
    if (ret != 0) goto fail;

    mbedtls_ssl_conf_authmode(&conf, insecure ? MBEDTLS_SSL_VERIFY_NONE
                                              : MBEDTLS_SSL_VERIFY_OPTIONAL);
    mbedtls_ssl_conf_ca_chain(&conf, &cacert, NULL);
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &ctr_drbg);

    ret = mbedtls_ssl_setup(&ssl, &conf);
    if (ret != 0) goto fail;

    if (!insecure) {
        (void)mbedtls_ssl_set_hostname(&ssl, host);
    }
    mbedtls_ssl_set_bio(&ssl, &server_fd, mbedtls_net_send, mbedtls_net_recv, NULL);

    while ((ret = mbedtls_ssl_handshake(&ssl)) != 0) {
        if (ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE)
            goto fail;
    }

    snprintf(req, sizeof(req),
             "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: MawaxOS/1.0\r\nConnection: close\r\n\r\n",
             path, host);
    {
        size_t rlen = strlen(req), sent = 0;
        while (sent < rlen) {
            ret = mbedtls_ssl_write(&ssl, (const unsigned char *)req + sent, rlen - sent);
            if (ret > 0) sent += (size_t)ret;
            else if (ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE)
                goto fail;
        }
    }

    fp = fopen(out_path, "wb");
    if (!fp) { ret = -1; goto fail; }

    for (;;) {
        ret = mbedtls_ssl_read(&ssl, buf, sizeof(buf));
        if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE)
            continue;
        if (ret <= 0) break;
        if (total == 0) {
            int i = 0;
            while (i < ret && i < (int)sizeof(status_line) - 1 &&
                   buf[i] != '\r' && buf[i] != '\n') {
                status_line[i] = (char)buf[i];
                i++;
            }
            status_line[i] = '\0';
        }
        fwrite(buf, 1, (size_t)ret, fp);
        total += ret;
        if (total >= 65536) break;
    }
    fclose(fp);
    fp = NULL;

    printf("OK %d %s %s\n", total, mbedtls_ssl_get_version(&ssl), status_line);
    mbedtls_ssl_close_notify(&ssl);
    ret = 0;
    goto cleanup;

fail:
    if (fp) fclose(fp);
    fprintf(stderr, "ERR tls_code=-0x%04x\n", (unsigned int)(-ret));
    ret = 1;

cleanup:
    mbedtls_net_free(&server_fd);
    mbedtls_x509_crt_free(&cacert);
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&conf);
    mbedtls_ctr_drbg_free(&ctr_drbg);
    mbedtls_entropy_free(&entropy);
    return ret;
}
