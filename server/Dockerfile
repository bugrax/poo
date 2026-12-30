FROM python:3.12-slim
RUN pip install --no-cache-dir aiohttp==3.11.18
WORKDIR /app
COPY app.py .
USER nobody
CMD ["python", "-u", "app.py"]
