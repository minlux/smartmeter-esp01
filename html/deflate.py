import zlib

# Read the content of the file to compress
with open('index.html', 'rb') as f:
    content = f.read()

# Compress the content using zlib
compressed_content = zlib.compress(content)

# Write the compressed content to a new file
with open('index.htmlz', 'wb') as f:
    f.write(compressed_content)
