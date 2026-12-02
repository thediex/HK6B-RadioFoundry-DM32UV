<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 Steven Moreno (HK6B) -->
# Publicación preventiva HK6B P121

Publicación inicial propuesta: código fuente y documentación, sin binarios. P121 funciona en el equipo del propietario; regresión integral pendiente.

- Inspección remota de seis ramas y filtro local de nombres históricos: sin coincidencias sensibles en el filtro aplicado. Registro local: 1308 commits, 31928 objetos comprobados, 688 blobs sin referencia activa, sin errores de integridad visibles. No constituye escaneo de contenido ni certificación.
- Exclusiones locales reforzadas; conservar respaldos fuera del repositorio. No reescribir historial ni borrar ramas sin revisión.
- Automatizaciones heredadas de release, site, HIL y publicación de galerías desactivadas en esta rama para la vista previa. Mantener Actions deshabilitado a nivel repositorio hasta revisar todas las ramas, permisos, runners, logs, artefactos y secretos.
- Antes de cambiar visibilidad: escanear todos los refs remotos con Gitleaks, revisar hallazgos y metadatos personales, verificar PR, tags, artefactos y dependencias. No publicar informes con secretos. Configurar rama predeterminada y descripción. No afirmar auditoría completa hasta obtener evidencia.
- Conservar LICENSE, AUTHORS, CONTRIBUTORS, avisos de terceros y atribución upstream. No publicar AMBE, código propietario, claves, registros privados ni volcados.
