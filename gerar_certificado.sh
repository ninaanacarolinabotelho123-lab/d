#!/bin/sh
# Gera um certificado autoassinado para testar a voz no celular (HTTPS).
# Uso: ./gerar_certificado.sh 192.168.0.10     (IP ou nome do computador que roda o servidor)
HOST="${1:-localhost}"
openssl req -x509 -newkey rsa:2048 -nodes -days 365 -keyout tp-key.pem -out tp-cert.pem \
  -subj "/CN=$HOST" -addext "subjectAltName=DNS:$HOST,IP:$HOST" 2>/dev/null || \
openssl req -x509 -newkey rsa:2048 -nodes -days 365 -keyout tp-key.pem -out tp-cert.pem -subj "/CN=$HOST"
echo "Gerado: tp-cert.pem e tp-key.pem"
echo "Rode:   TP_TLS_CERT=tp-cert.pem TP_TLS_KEY=tp-key.pem python3 server.py"
echo "No celular, abra https://$HOST:8080 uma vez e aceite o aviso do certificado."
