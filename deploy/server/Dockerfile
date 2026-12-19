# SPDX-License-Identifier: GPL-3.0-only
FROM python:3.12-slim-bookworm
WORKDIR /opt/deep/app
COPY LICENSE app.py server.py preset_bank.py index16.html ./
ENV PYTHONDONTWRITEBYTECODE=1 PYTHONUNBUFFERED=1
USER 1000:1000
ENTRYPOINT ["python3","-B","app.py"]
