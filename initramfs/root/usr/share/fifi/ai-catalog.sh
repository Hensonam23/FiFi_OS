HF=https://huggingface.co/bartowski

# id | Name | size | RAM | GPU | URL
MODELS="
qwen2.5-0.5b|Qwen2.5 0.5B|0.4GB|2GB|none|$HF/Qwen2.5-0.5B-Instruct-GGUF/resolve/main/Qwen2.5-0.5B-Instruct-Q4_K_M.gguf
llama3.2-1b|Llama 3.2 1B|0.8GB|4GB|none|$HF/Llama-3.2-1B-Instruct-GGUF/resolve/main/Llama-3.2-1B-Instruct-Q4_K_M.gguf
qwen2.5-1.5b|Qwen2.5 1.5B|0.9GB|4GB|none|$HF/Qwen2.5-1.5B-Instruct-GGUF/resolve/main/Qwen2.5-1.5B-Instruct-Q4_K_M.gguf
gemma2-2b|Gemma 2 2B|1.6GB|6GB|optional|$HF/gemma-2-2b-it-GGUF/resolve/main/gemma-2-2b-it-Q4_K_M.gguf
llama3.2-3b|Llama 3.2 3B|2.0GB|8GB|opt 4GB+|$HF/Llama-3.2-3B-Instruct-GGUF/resolve/main/Llama-3.2-3B-Instruct-Q4_K_M.gguf
phi3.5-mini|Phi-3.5 Mini|2.2GB|8GB|opt 4GB+|$HF/Phi-3.5-mini-instruct-GGUF/resolve/main/Phi-3.5-mini-instruct-Q4_K_M.gguf
mistral-7b|Mistral 7B|4.1GB|16GB|6GB+|$HF/Mistral-7B-Instruct-v0.3-GGUF/resolve/main/Mistral-7B-Instruct-v0.3-Q4_K_M.gguf
qwen2.5-7b|Qwen2.5 7B|4.7GB|16GB|6GB+|$HF/Qwen2.5-7B-Instruct-GGUF/resolve/main/Qwen2.5-7B-Instruct-Q4_K_M.gguf
llama3.1-8b|Llama 3.1 8B|4.6GB|16GB|8GB+|$HF/Meta-Llama-3.1-8B-Instruct-GGUF/resolve/main/Meta-Llama-3.1-8B-Instruct-Q4_K_M.gguf
gemma2-9b|Gemma 2 9B|5.4GB|16GB|8GB+|$HF/gemma-2-9b-it-GGUF/resolve/main/gemma-2-9b-it-Q4_K_M.gguf
qwen2.5-14b|Qwen2.5 14B|9.0GB|32GB|12GB+|$HF/Qwen2.5-14B-Instruct-GGUF/resolve/main/Qwen2.5-14B-Instruct-Q4_K_M.gguf
qwen2.5-32b|Qwen2.5 32B|18.5GB|48GB|24GB+|$HF/Qwen2.5-32B-Instruct-GGUF/resolve/main/Qwen2.5-32B-Instruct-Q4_K_M.gguf
"
