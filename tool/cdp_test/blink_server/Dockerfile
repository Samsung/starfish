# build.sh supplies a reviewed base with Apache, PHP CGI, and Perl.
ARG BASE
FROM ${BASE}
USER root
COPY assets/ /service/assets/
COPY httpd.conf health.php entrypoint.sh blink-revision.json /service/
RUN mkdir -p /service/empty && chmod -R a-w /service && \
    find /service/assets -type f \( -name '*.pl' -o -name '*.cgi' \) -exec chmod a+rx {} + && \
    chmod a+rx /service/entrypoint.sh
USER 65534:65534
EXPOSE 8000
ENTRYPOINT ["/service/entrypoint.sh"]
