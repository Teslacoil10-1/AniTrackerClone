import React, { useEffect, useState, useCallback } from 'react';
import './styles/modal.css';
import { useAnimeStore } from '../src/stores/useAnimeStore';
import { api } from '../src/api';

const AddModal = ({ onAdded }) => {
  const toggleModal = useAnimeStore((state) => state.toggleModal);
  const [isClosing, setIsClosing] = useState(false);

  const [name, setName] = useState('');
  const [id, setId] = useState('');
  const [imageUri, setImageUri] = useState('');
  const [adminKey, setAdminKey] = useState(
    () => sessionStorage.getItem('admin_token') || ''
  );
  const [error, setError] = useState('');
  const [isSubmitting, setIsSubmitting] = useState(false);

  const handleClose = useCallback(() => {
    setIsClosing(true);
  }, []);

  useEffect(() => {
    const handleKeyDown = (e) => {
      if (e.key === 'Escape') handleClose();
    };
    window.addEventListener('keydown', handleKeyDown);
    return () => window.removeEventListener('keydown', handleKeyDown);
  }, [handleClose]);

  const handleAnimationEnd = () => {
    if (isClosing) {
      toggleModal();
    }
  };

  const handleAdd = async (e) => {
    e.preventDefault();
    setError('');
    setIsSubmitting(true);

    if (adminKey.trim()) {
      sessionStorage.setItem('admin_token', adminKey.trim());
    }

    const payload = {
      name: name.trim(),
      id: id.trim(),
      imageUri: imageUri.trim(),
    };

    try {
      await api.post('/add', payload);
      if (onAdded) onAdded(payload);
      handleClose();
    } catch (err) {
      if (err.response?.status === 401) {
        sessionStorage.removeItem('admin_token');
        setError('Invalid admin key');
      } else {
        setError(err.response?.data?.error || 'Failed to add anime');
      }
    } finally {
      setIsSubmitting(false);
    }
  };

  return (
    <div
      className={`modalOverlay ${isClosing ? 'closing' : ''}`}
      onClick={handleClose}
    >
      <div
        className={`modalContent ${isClosing ? 'closing' : ''}`}
        onClick={(e) => e.stopPropagation()}
        onAnimationEnd={handleAnimationEnd}
      >
        <div className="modalHeader">
          <h2>Add Anime</h2>
          <button
            className="closeBtn"
            onClick={handleClose}
            aria-label="Close modal"
          >
            &times;
          </button>
        </div>

        <form className="modalForm" onSubmit={handleAdd}>
          <div className="formGroup">
            <label htmlFor="anime-name">Name</label>
            <input
              id="anime-name"
              type="text"
              placeholder="e.g. Steins;Gate"
              value={name}
              onChange={(e) => setName(e.target.value)}
              required
            />
          </div>

          <div className="formGroup">
            <label htmlFor="anime-id">ID</label>
            <input
              id="anime-id"
              type="text"
              placeholder="e.g. 9253"
              value={id}
              onChange={(e) => setId(e.target.value)}
              required
            />
          </div>

          <div className="formGroup">
            <label htmlFor="anime-image">Image URI</label>
            <input
              id="anime-image"
              type="url"
              placeholder="https://..."
              value={imageUri}
              onChange={(e) => setImageUri(e.target.value)}
              required
            />
          </div>

          <div className="formGroup">
            <label htmlFor="admin-key">DB Password key</label>
            <input
              id="admin-key"
              type="password"
              placeholder="Really thought i would let you access the db"
              value={adminKey}
              onChange={(e) => setAdminKey(e.target.value)}
              required
            />
          </div>

          {error && <p className="formError">{error}</p>}

          <div className="modalActions">
            <button type="button" className="cancelBtn" onClick={handleClose}>
              Cancel
            </button>
            <button type="submit" className="submitBtn" disabled={isSubmitting}>
              {isSubmitting ? 'Adding...' : 'Add Anime'}
            </button>
          </div>
        </form>
      </div>
    </div>
  );
};

export default AddModal;